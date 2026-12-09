#include "GameSessions.h"
#include "ai/Search/Search.h"
#include "ai/NativeEngine.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <functional>
#include <future>
#include <map>
#include <optional>
#include <sstream>
#include <utility>
#include <vector>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace web {
namespace {
using Clock=std::chrono::steady_clock;
using Params=std::map<std::string,std::string,std::less<>>;
struct LevelInfo {
    const char* name;
    int budgetMs;
};
constexpr std::array<LevelInfo,6> levels{{
    {"入门",500},
    {"初级",3000},
    {"中级",7000},
    {"高级",15000},
    {"宗师",20000},
    {"GomoCup",60000}
}};
constexpr int budgetOf(int level) {
    return levels[static_cast<std::size_t>(level)].budgetMs;
}
constexpr int cells=BoardConst::SIZE*BoardConst::SIZE;
constexpr std::size_t maxSearches=2, maxWorkers=4, maxActiveGames=12, maxGames=128;

constexpr const char* modelId(EngineModel model) {
    return model==EngineModel::Rapfi ? "rapfi" : "alert-einstein";
}

int hexDigit(char c) {
    if(c>='0' && c<='9') return c-'0';
    if(c>='a' && c<='f') return c-'a'+10;
    if(c>='A' && c<='F') return c-'A'+10;
    return -1;
}

bool decode(std::string_view in,std::string& out) {
    for(std::size_t i=0;i<in.size();++i) {
        char c=in[i];
        if(c=='%') {
            if(i+2>=in.size()) return false;
            const int hi=hexDigit(in[i+1]), lo=hexDigit(in[i+2]);
            if(hi<0 || lo<0) return false;
            c=static_cast<char>(hi*16+lo);
            i+=2;
        } else if(c=='+') c=' ';
        if(c=='\0') return false;
        out+=c;
    }
    return true;
}

std::optional<Params> parseParams(std::string_view text) {
    if(text.size()>4096) return {};
    Params params;
    while(!text.empty()) {
        const auto amp=text.find('&');
        const auto pair=text.substr(0,amp);
        const auto equal=pair.find('=');
        if(equal==std::string_view::npos || equal==0 || params.size()>=8) return {};
        std::string key,value;
        if(!decode(pair.substr(0,equal),key) || !decode(pair.substr(equal+1),value) ||
           !params.emplace(std::move(key),std::move(value)).second) return {};
        if(amp==std::string_view::npos) break;
        text.remove_prefix(amp+1);
    }
    return params;
}

std::string_view field(const Params& params,std::string_view key) {
    const auto it=params.find(key);
    return it==params.end() ? std::string_view{} : std::string_view(it->second);
}

template<class Integer>
bool number(std::string_view text,Integer& value) {
    if(text.empty()) return false;
    const auto read=std::from_chars(text.data(),text.data()+text.size(),value);
    return read.ec==std::errc{} && read.ptr==text.data()+text.size();
}

bool validLevel(int level) {
    return level>=0 && static_cast<std::size_t>(level)<levels.size();
}

// 一次读取同一轮的候选、深度和胜率；各项用 0 表示尚无回报。
constexpr int packProgress(int depth,Point root,std::optional<int> estimate) {
    const int cell=root.isValid() ? 1+pointToId(root) : 0;
    return ((estimate?*estimate+1:0)<<16)|(std::clamp(depth,0,255)<<8)|cell;
}
constexpr int progressDepth(int progress) { return (progress>>8)&255; }
constexpr std::optional<int> progressEstimate(int progress) {
    const int estimate=progress>>16;
    return estimate ? std::optional<int>{estimate-1} : std::nullopt;
}
constexpr Point progressPoint(int progress) {
    const int cell=(progress&255)-1;
    return cell>=0 && cell<BoardConst::SIZE*BoardConst::SIZE ? idToPoint(cell) : Point{};
}

std::string_view trim(std::string_view text) {
    const auto first=text.find_first_not_of(' ');
    if(first==std::string_view::npos) return {};
    return text.substr(first,text.find_last_not_of(' ')-first+1);
}

bool validName(std::string_view name) {
    if(name.empty() || name.size()>192) return false;
    for(unsigned char c:name) if(c<32 || c==127) return false;
    const int length=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name.data(),
                                        static_cast<int>(name.size()),nullptr,0);
    return length>0 && length<=48;
}

void quote(std::ostream& out,std::string_view text) {
    static constexpr char hex[]="0123456789abcdef";
    out.put('"');
    for(unsigned char c:text) {
        if(c=='"' || c=='\\') { out.put('\\'); out.put(static_cast<char>(c)); }
        else if(c<32) out<<"\\u00"<<hex[c>>4]<<hex[c&15];
        else out.put(static_cast<char>(c));
    }
    out.put('"');
}

template<class T>
void nullable(std::ostream& out,const std::optional<T>& value) {
    if(value) out<<*value;
    else out<<"null";
}

ApiReply bad(int status,std::string_view text) {
    std::ostringstream out;
    out<<"{\"error\":";
    quote(out,text);
    out<<'}';
    return {status,out.str()};
}

const char* color(Stone stone) {
    return stone==Stone::Black ? "black" : "white";
}

struct CpuSampler {
    static std::uint64_t units(const FILETIME& time) {
        return (std::uint64_t{time.dwHighDateTime}<<32)|time.dwLowDateTime;
    }

    void sample() {
        const auto now=Clock::now();
        if(now<next) return;
        next=now+std::chrono::milliseconds(500);
        FILETIME idle{},kernel{},user{};
        if(!GetSystemTimes(&idle,&kernel,&user)) { cpu.reset(); return; }
        const auto total=units(kernel)+units(user), idleUnits=units(idle);
        if(havePrevious && total>previousTotal && idleUnits>=previousIdle) {
            const auto spent=total-previousTotal, unused=idleUnits-previousIdle;

            if(unused<=spent) cpu=static_cast<int>((spent-unused)*100.0/spent+0.5);
            else cpu.reset();
        }
        havePrevious=true;
        previousTotal=total;
        previousIdle=idleUnits;
    }

    Clock::time_point next=Clock::time_point::min();
    std::uint64_t previousTotal=0, previousIdle=0;
    bool havePrevious=false;
    std::optional<int> cpu;
};

struct MoveInfo {
    std::optional<int> score,depth;
    long long elapsedMs;
    std::optional<long long> nodes;
    EngineModel model;
    std::optional<int> winEstimate;
};

MoveInfo moveInfo(const EngineResult& output,EngineModel model) {
    const auto& result=output.search;
    MoveInfo info{{},{},result.elapsedMs,{},model,output.winEstimate};
    if(model==EngineModel::Rapfi) {
        if(result.depth>0) info.depth=result.depth;
        return info;
    }
    info.nodes=result.nodes;
    using Reason=SearchReason;
    switch(result.reason) {
        case Reason::Normal:
        case Reason::Fallback:
        case Reason::MultipleThreatLoss:
            if(result.depth>0) {
                info.depth=result.depth;
                info.score=result.score;
            }
            break;
        case Reason::ImmediateWin:
        case Reason::VCFProof:
        case Reason::ThreatProof:
            info.score=result.score;
            break;
        case Reason::Opening:
        case Reason::ForcedDefense:
            break;
    }
    return info;
}

struct Job {
    Job(std::uint64_t revision,int level,EngineModel model): revision(revision),level(level),model(model) {}
    const std::uint64_t revision;
    const int level;
    const EngineModel model;
    std::atomic<bool> cancel{false},started{false};
    std::atomic<Clock::duration::rep> startTicks{0};
    std::atomic<int> progress{0};
    std::future<EngineResult> result;
};

struct Game {
    Game(int id,std::string name,Stone human,int level)
        : id(id),level(level),name(std::move(name)),human(human) {
        moves.reserve(cells);
    }

    bool currentJob() const { return job && job->revision==revision && !job->cancel.load(); }
    bool aiTurn() const {
        return board.checkWin()==Stone::Empty && board.getHistory().size()<cells &&
               board.getCurrentPlayer()!=human;
    }
    bool canUndo() const { return !archived && board.getHistory().size()>(human==Stone::White ? 1u : 0u); }

    int id,level;
    EngineModel model=EngineModel::AlertEinstein;
    std::string name,error;
    Stone human;
    std::uint64_t revision=0,queueTicket=0,lastUse=0,lastAiMove=0;
    bool archived=false;
    Board board;
    std::vector<std::optional<MoveInfo>> moves;
    std::unique_ptr<NativeEngine> worker;
    std::unique_ptr<Job> job;
};

std::string_view phase(const Game& game) {
    if(game.archived) return "archived";
    const auto winner=game.board.checkWin();
    if(winner!=Stone::Empty) return winner==game.human ? "won" : "lost";
    if(game.moves.size()==cells) return "draw";
    if(!game.error.empty()) return "error";
    if(!game.aiTurn()) return "player";
    if(!game.currentJob()) return "queued";
    return game.job->started.load() ? "thinking" : "preparing";
}

void summary(std::ostream& out,const Game& game,std::string_view currentPhase) {
    out<<"{\"id\":"<<game.id<<",\"name\":";
    quote(out,game.name);
    out<<",\"human\":\""<<color(game.human)<<"\",\"phase\":\""<<currentPhase
       <<"\",\"level\":"<<game.level<<",\"ply\":"<<game.moves.size()
       <<",\"lastAiMove\":"<<game.lastAiMove<<",\"model\":\""<<modelId(game.model)<<'"';
}

void detail(std::ostream& out,const Game& game,std::string_view currentPhase) {
    summary(out,game,currentPhase);
    out<<",\"revision\":"<<game.revision<<",\"moves\":[";
    const auto& history=game.board.getHistory();
    const MoveInfo* last=nullptr;
    for(std::size_t i=0;i<history.size();++i) {
        if(i) out<<',';
        const auto p=history[i];
        out<<"{\"x\":"<<p.x<<",\"y\":"<<p.y<<",\"color\":\""<<color(game.board.at(p))<<"\",\"score\":";
        if(game.moves[i]) {
            last=&*game.moves[i];
            nullable(out,last->score);
        } else out<<"null";
        out<<'}';
    }
    const bool current=game.currentJob();
    const bool searching=currentPhase=="thinking";
    const bool waiting=currentPhase=="queued" || currentPhase=="preparing";
    const int progress=searching ? game.job->progress.load() : 0;
    const Point root=progressPoint(progress);

    out<<"],\"candidate\":";
    if(root.isValid() && game.board.at(root)==Stone::Empty) out<<'['<<root.x<<','<<root.y<<']';
    else out<<"null";
    std::optional<long long> elapsed,nodes;
    std::optional<int> depth;
    if(searching) {
        const auto start=Clock::time_point(Clock::duration(game.job->startTicks.load()));
        const auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-start).count();
        elapsed=std::clamp<long long>(ms,0,budgetOf(game.job->level));
        const int reportedDepth=progressDepth(progress);
        if(reportedDepth) depth=reportedDepth;
    } else if(last && !waiting) {
        elapsed=last->elapsedMs;
        nodes=last->nodes;
        depth=last->depth;
    }
    out<<",\"elapsedMs\":";
    nullable(out,elapsed);
    out<<",\"depth\":";
    nullable(out,depth);
    out<<",\"budgetMs\":"<<budgetOf(game.level)<<",\"searchBudgetMs\":";
    if(current) out<<budgetOf(game.job->level);
    else out<<"null";
    out<<",\"searchModel\":";
    if(current) quote(out,modelId(game.job->model));
    else out<<"null";
    out<<",\"nodes\":";
    nullable(out,nodes);
    std::optional<int> aiWinEstimate;
    const auto winner=game.board.checkWin();
    if(winner!=Stone::Empty) aiWinEstimate=winner==game.human ? 0 : 100;
    else if(game.moves.size()==cells) aiWinEstimate=50;
    else if(searching) aiWinEstimate=progressEstimate(progress);
    // 玩家已落子但引擎还没回报时，不沿用上一手的数字。
    else if(last && last->model==game.model && !game.moves.empty() && game.moves.back()) {
        if(last->winEstimate) aiWinEstimate=last->winEstimate;
        else if(last->score) {
            const int score=*last->score;
            if(score>=SearchScore::MateThreshold) aiWinEstimate=100;
            else if(score<=-SearchScore::MateThreshold) aiWinEstimate=0;
            else aiWinEstimate=std::clamp(static_cast<int>(std::lround(100.0/(1.0+std::exp(-score/800.0)))),1,99);
        }
    }
    out<<",\"aiWinEstimate\":";
    nullable(out,aiWinEstimate);
    out<<",\"finished\":"<<((winner!=Stone::Empty || game.moves.size()==cells)?"true":"false");
    out<<",\"error\":";
    if(game.error.empty() || game.archived) out<<"null";
    else quote(out,game.error);
    out<<",\"canUndo\":"<<(game.canUndo()?"true":"false")<<'}';
}
}

struct GameSessions::Impl {
    Impl(std::filesystem::path workerDir,int level)
        : workerDir(std::move(workerDir)),
          defaultLevel(validLevel(level)?level:5) {
        create({},Stone::Black,defaultLevel);
    }

    ~Impl() {
        for(auto& pair:games) if(pair.second->job) pair.second->job->cancel.store(true);
        for(auto& pair:games) pair.second->job.reset();
    }


    int create(std::string name,Stone human,int level) {
        const int id=nextId++;
        if(name.empty()) name=u8"对局 "+std::to_string(id);
        auto game=std::make_unique<Game>(id,std::move(name),human,level);
        schedule(*game);
        games.emplace(id,std::move(game));
        return id;
    }

    void schedule(Game& game) {
        if(game.archived || !game.error.empty() || !game.aiTurn() || game.currentJob()) {
            game.queueTicket=0;
        } else if(game.queueTicket==0) {
            game.queueTicket=nextTicket++;
        }
    }

    void invalidate(Game& game) {
        ++game.revision;
        game.lastAiMove=0;
        game.queueTicket=0;
        game.error.clear();
        if(game.job) game.job->cancel.store(true);
        else game.worker.reset();
    }

    void trimWorkers() {
        std::size_t n=0;
        Game* oldest=nullptr;
        for(auto& pair:games) {
            auto& game=*pair.second;
            if(!game.worker) continue;
            ++n;
            if(!game.job && (!oldest || game.lastUse<oldest->lastUse)) oldest=&game;
        }
        if(n>=maxWorkers && oldest) oldest->worker.reset();
    }

    void start(Game& game) {
        game.lastUse=game.queueTicket;
        game.queueTicket=0;
        try {
            if(game.worker && game.worker->model()!=game.model) game.worker.reset();
            if(!game.worker) {
                trimWorkers();
                game.worker=std::make_unique<NativeEngine>(workerDir,game.model);
            }
            auto pending=std::make_unique<Job>(game.revision,game.level,game.model);
            auto* job=pending.get();
            auto* worker=game.worker.get();
            pending->result=std::async(std::launch::async,[job,worker,board=game.board] {
                if(!worker->prepare(&job->cancel) || job->cancel.load()) {
                    EngineResult output;
                    output.search.status=SearchStatus::Cancelled;
                    return output;
                }
                const auto startAt=Clock::now();
                job->startTicks.store(startAt.time_since_epoch().count());
                job->started.store(true);
                auto output=worker->think(board,budgetOf(job->level),&job->cancel,[job](Point p,int depth,std::optional<int> estimate) {
                    job->progress.store(packProgress(depth,p,estimate));
                });
                output.search.elapsedMs=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-startAt).count();
                return output;
            });
            game.job=std::move(pending);
        } catch(const std::exception& e) {
            std::fprintf(stderr,"neural-defense: %s\n",e.what());
            game.error=u8"无法启动 AI，请重试。";
            game.worker.reset();
        }
    }

    void collect(Game& game) {
        if(!game.job || game.job->result.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready) return;
        auto job=std::move(game.job);
        // 悔棋或重开后，旧任务即使算完也不能落子。
        const bool current=job->revision==game.revision && !job->cancel.load() && !game.archived && game.aiTurn();
        try {
            const auto output=job->result.get();
            const auto& result=output.search;
            if(!current) {
                game.worker.reset();
            } else if(result.status!=SearchStatus::Move ||
                      !game.board.place(result.move,game.board.getCurrentPlayer())) {
                game.error=u8"AI 未能落子，请重试。";
                game.worker.reset();
            } else {
                ++game.revision;
                game.moves.push_back(moveInfo(output,job->model));
                game.lastAiMove=game.revision;

            }
        } catch(const std::exception& e) {
            std::fprintf(stderr,"neural-defense: %s\n",e.what());
            if(current) game.error=u8"AI 搜索失败，请重试。";
            game.worker.reset();
        }
        schedule(game);
    }

    void tick() {
        cpu.sample();
        std::size_t running=0;
        for(auto& pair:games) {
            collect(*pair.second);
            if(pair.second->job) ++running;
        }
        while(running<maxSearches) {
            Game* first=nullptr;
            for(auto& pair:games) {
                auto& game=*pair.second;
                if(game.queueTicket && !game.job && (!first || game.queueTicket<first->queueTicket)) first=&game;
            }
            if(!first) break;
            start(*first);
            if(first->job) ++running;
        }
    }

    Game* find(int id) {
        const auto it=games.find(id);
        return it==games.end() ? nullptr : it->second.get();
    }

    ApiReply state(std::string_view query) {
        const auto params=parseParams(query);
        if(!params) return bad(400,u8"对局查询无效。");
        const Game* selected=nullptr;
        if(!params->empty()) {
            int id=0;
            if(params->size()!=1 || !number(field(*params,"id"),id) || id<1)
                return bad(400,u8"对局编号无效。");
            selected=find(id);
        } else {
            for(const auto& pair:games) if(!pair.second->archived) {
                selected=pair.second.get();
                break;
            }
        }
        std::ostringstream out;
        out<<"{\"games\":[";
        bool first=true;
        int thinking=0;
        std::string_view selectedPhase;
        for(const auto& pair:games) {
            const auto& game=*pair.second;
            const auto currentPhase=phase(game);
            if(&game==selected) selectedPhase=currentPhase;
            if(!first) out<<',';
            first=false;
            summary(out,game,currentPhase);
            out<<'}';
            thinking+=currentPhase=="thinking";
        }
        out<<"],\"game\":";
        if(selected) detail(out,*selected,selectedPhase);
        else out<<"null";
        out<<",\"cpu\":";
        nullable(out,cpu.cpu);
        out<<",\"levels\":[";
        for(std::size_t i=0;i<levels.size();++i) {
            if(i) out<<',';
            out<<"{\"name\":";
            quote(out,levels[i].name);
            out<<",\"budgetMs\":"<<levels[i].budgetMs<<'}';
        }
        out<<"],\"thinking\":"<<thinking<<",\"limit\":"<<maxSearches<<'}';
        return {200,out.str()};
    }

    std::size_t activeGames() const {
        return static_cast<std::size_t>(std::count_if(games.begin(),games.end(),
            [](const auto& pair) { return !pair.second->archived; }));
    }

    ApiReply action(std::string_view form) {
        const auto params=parseParams(form);
        if(!params) return bad(400,u8"对局操作无效。");
        const auto op=field(*params,"action");
        if(op=="new") {
            if(activeGames()>=maxActiveGames) return bad(409,u8"对局已满，请先归档一盘。");
            if(games.size()>=maxGames) return bad(409,u8"本次运行的对局已满，请重启程序。");
            const auto human=field(*params,"human");
            if(human!="black" && human!="white") return bad(400,u8"请选择执黑或执白。");
            const auto name=trim(field(*params,"name"));
            if(!name.empty() && !validName(name)) return bad(400,u8"对局名无效（最多 48 个字符）。");
            int level=defaultLevel;
            if(params->count("level") && (!number(field(*params,"level"),level) || !validLevel(level)))
                return bad(400,u8"难度档位无效。");
            const int id=create(std::string(name),human=="black"?Stone::Black:Stone::White,level);
            return {200,"{\"id\":"+std::to_string(id)+"}"};
        }

        int id=0;
        if(!number(field(*params,"id"),id) || id<1) return bad(400,u8"对局编号无效。");
        auto* selected=find(id);
        if(!selected) return bad(404,u8"找不到这盘棋。");
        auto& game=*selected;
        if(op=="restore") {
            if(game.archived) {
                if(activeGames()>=maxActiveGames) return bad(409,u8"对局已满，请先归档一盘。");
                invalidate(game);
                game.archived=false;
            }
        } else if(op=="archive") {
            if(!game.archived) {
                invalidate(game);
                game.archived=true;
            }
        } else if(game.archived) {
            return bad(409,u8"请先恢复这盘棋。");
        } else if(op=="move") {
            std::uint64_t revision=0;
            Point point;
            if(!number(field(*params,"revision"),revision) || !number(field(*params,"x"),point.x) ||
               !number(field(*params,"y"),point.y) || !point.isValid()) return bad(400,u8"落子坐标无效。");
            if(revision!=game.revision) return bad(409,u8"棋盘已更新，请重新落子。");
            if(phase(game)!="player") return bad(409,u8"现在不能落子。");
            if(!game.board.place(point,game.human)) return bad(409,u8"这个位置不能落子。");
            ++game.revision;
            game.moves.push_back(std::nullopt);
        } else if(op=="rename") {
            const auto name=trim(field(*params,"name"));
            if(!validName(name)) return bad(400,u8"对局名无效（最多 48 个字符）。");
            game.name=name;
        } else if(op=="level") {
            int level=0;
            if(!number(field(*params,"level"),level) || !validLevel(level)) return bad(400,u8"难度档位无效。");
            game.level=level;
            // 搜索中改档位：丢弃旧预算的任务，按新预算重新排。
            if(game.currentJob()) invalidate(game);
        } else if(op=="model") {
            const auto model=field(*params,"model");
            if(model!=modelId(EngineModel::Rapfi) && model!=modelId(EngineModel::AlertEinstein))
                return bad(400,u8"模型无效。");
            const auto selectedModel=model==modelId(EngineModel::Rapfi) ? EngineModel::Rapfi : EngineModel::AlertEinstein;
            if(game.model!=selectedModel) {
                // 已经开跑的任务继续使用启动时的模型。
                game.model=selectedModel;
                game.error.clear();
            }
        } else if(op=="undo") {
            if(!game.canUndo()) return bad(409,u8"没有可撤回的落子。");
            invalidate(game);
            const int count=game.board.at(game.board.getLastMove())==game.human?1:2;
            for(int i=0;i<count;++i) game.board.undo();
            game.moves.resize(game.board.getHistory().size());
        } else if(op=="restart") {
            invalidate(game);
            game.board.reset();
            game.moves.clear();
        } else if(op=="retry") {
            if(game.error.empty() || !game.aiTurn()) return bad(409,u8"当前无需重试。");
            invalidate(game);
        } else {
            return bad(400,u8"未知的对局操作。");
        }
        schedule(game);
        return {200,"{\"ok\":true}"};
    }

    std::filesystem::path workerDir;
    int defaultLevel,nextId=1;
    std::uint64_t nextTicket=1;
    std::map<int,std::unique_ptr<Game>> games;
    CpuSampler cpu;
};

GameSessions::GameSessions(std::filesystem::path workerDir,int defaultLevel)
    : impl_(std::make_unique<Impl>(std::move(workerDir),defaultLevel)) {}
GameSessions::~GameSessions()=default;
void GameSessions::tick() { impl_->tick(); }
ApiReply GameSessions::state(std::string_view query) { return impl_->state(query); }
ApiReply GameSessions::action(std::string_view form) { return impl_->action(form); }
}
