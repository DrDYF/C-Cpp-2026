#include "NativeEngine.h"
#include "ai/WorkerProtocol.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace {
using Clock=std::chrono::steady_clock;
struct Interrupted {};
struct Handle {
    HANDLE value=nullptr;
    ~Handle() { if(value && value!=INVALID_HANDLE_VALUE) CloseHandle(value); }
    Handle()=default;
    Handle(const Handle&)=delete;
    Handle& operator=(const Handle&)=delete;
};

void require(BOOL success,const char* text) {
    if(!success) {
        const DWORD error=GetLastError();
        throw std::runtime_error(std::string(text)+" (Win32 "+std::to_string(error)+")");
    }
}

class StartupAttributes {
public:
    StartupAttributes() {
        SIZE_T size=0;
        InitializeProcThreadAttributeList(nullptr,1,0,&size);
        require(size!=0,"AI startup attribute size failed");
        storage_.resize(size);
        auto list=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage_.data());
        require(InitializeProcThreadAttributeList(list,1,0,&size),"AI startup attributes failed");
        list_=list;
    }
    ~StartupAttributes() { DeleteProcThreadAttributeList(list_); }
    StartupAttributes(const StartupAttributes&)=delete;
    StartupAttributes& operator=(const StartupAttributes&)=delete;
    LPPROC_THREAD_ATTRIBUTE_LIST get() const { return list_; }
private:
    std::vector<unsigned char> storage_;
    LPPROC_THREAD_ATTRIBUTE_LIST list_=nullptr;
};

void check(Clock::time_point deadline,const std::atomic<bool>* cancel,const char* timeout) {
    if(cancel && cancel->load()) throw Interrupted{};
    if(Clock::now()>=deadline) throw std::runtime_error(timeout);
}

constexpr char initializationTimeout[]="AI initialization deadline exceeded";
constexpr char searchTimeout[]="AI search deadline exceeded";

template<class T>
bool readNumber(std::string_view text,T& value) {
    if(text.empty()) return false;
    const auto* end=text.data()+text.size();
    const auto result=std::from_chars(text.data(),end,value);
    return result.ec==std::errc{} && result.ptr==end;
}

bool readPoint(std::string_view text,Point& point) {
    const auto comma=text.find(',');
    return comma!=std::string_view::npos &&
           readNumber(text.substr(0,comma),point.x) && readNumber(text.substr(comma+1),point.y);
}

struct RapfiIteration {
    Point best;
    int depth=0;
    std::optional<int> winEstimate;
};

} // namespace

struct NativeEngine::Process {
    Handle process,input,output,job;
    std::string pendingText;

    bool running() const { return process.value && WaitForSingleObject(process.value,0)==WAIT_TIMEOUT; }

    ~Process() {

        if (process.value) {
            if (running()) TerminateProcess(process.value,1);
            // TerminateProcess 是异步的；等进程真正退出，镜像解锁后调用方才能删文件。
            WaitForSingleObject(process.value,5000);
        }
    }

    void start(const std::filesystem::path& directory,const wchar_t* program) {
        const auto exe=directory/program;
        Handle childInput,childOutput;
        SECURITY_ATTRIBUTES security{sizeof(security),nullptr,TRUE};
        require(CreatePipe(&childInput.value,&input.value,&security,65536),"AI input pipe failed");
        require(CreatePipe(&output.value,&childOutput.value,&security,65536),"AI output pipe failed");
        require(SetHandleInformation(input.value,HANDLE_FLAG_INHERIT,0),"AI input handle failed");
        require(SetHandleInformation(output.value,HANDLE_FLAG_INHERIT,0),"AI output handle failed");

        job.value=CreateJobObjectW(nullptr,nullptr);
        require(job.value!=nullptr,"AI process job failed");
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{};
        limit.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        require(SetInformationJobObject(job.value,JobObjectExtendedLimitInformation,&limit,sizeof(limit)),
                "AI process job setup failed");


        HANDLE inherited[]{childInput.value,childOutput.value};
        StartupAttributes attributes;
        require(UpdateProcThreadAttribute(attributes.get(),0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                          inherited,sizeof(inherited),nullptr,nullptr),
                "AI pipe inheritance setup failed");
        STARTUPINFOEXW startup{};
        startup.StartupInfo.cb=sizeof(startup);
        startup.StartupInfo.dwFlags=STARTF_USESTDHANDLES;
        startup.StartupInfo.hStdInput=childInput.value;
        startup.StartupInfo.hStdOutput=childOutput.value;
        startup.StartupInfo.hStdError=childOutput.value;
        startup.lpAttributeList=attributes.get();


        std::wstring command=L"\""+exe.wstring()+L"\"";
        PROCESS_INFORMATION info{};
        require(CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,TRUE,
                               EXTENDED_STARTUPINFO_PRESENT|CREATE_NO_WINDOW|CREATE_SUSPENDED,
                               nullptr,directory.c_str(),&startup.StartupInfo,&info),"Cannot start native AI");
        process.value=info.hProcess;
        Handle thread;
        thread.value=info.hThread;
        require(AssignProcessToJobObject(job.value,process.value),"Cannot attach native AI to job");
        require(ResumeThread(thread.value)!=DWORD(-1),"Cannot resume native AI");
    }

    void writeAll(const void* data,std::size_t bytes) {
        const auto* cursor=static_cast<const char*>(data);
        while(bytes) {
            DWORD written=0;
            const auto chunk=static_cast<DWORD>(std::min<std::size_t>(bytes,1u<<20));
            require(WriteFile(input.value,cursor,chunk,&written,nullptr),"AI command failed");
            if(!written) throw std::runtime_error("Incomplete AI command");
            cursor+=written;
            bytes-=written;
        }
    }

    void sendRequest(const ai::worker::Request& request) {
        writeAll(&request,sizeof(request));
    }

    void sendText(std::string_view text) { writeAll(text.data(),text.size()); }

    std::string readLine(Clock::time_point deadline,const std::atomic<bool>* cancel,const char* timeout) {
        for(;;) {
            check(deadline,cancel,timeout);
            const auto end=pendingText.find('\n');
            if(end!=std::string::npos) {
                auto line=pendingText.substr(0,end);
                pendingText.erase(0,end+1);
                if(!line.empty() && line.back()=='\r') line.pop_back();
                return line;
            }
            if(pendingText.size()>=8192) throw std::runtime_error("Rapfi response line too long");
            char chunk[1024];
            pendingText.append(chunk,readSome(chunk,sizeof(chunk),deadline,cancel,timeout));
        }
    }

    std::string readRapfiLine(Clock::time_point deadline,const std::atomic<bool>* cancel,const char* timeout) {
        auto line=readLine(deadline,cancel,timeout);
        if(line.rfind("ERROR",0)==0 || line.rfind("UNKNOWN",0)==0)
            throw std::runtime_error(line);
        return line;
    }

    ai::worker::Reply readReply(Clock::time_point deadline,const std::atomic<bool>* cancel,const char* timeout) {
        ai::worker::Reply reply{};
        readExact(&reply,sizeof(reply),deadline,cancel,timeout);
        if(reply.magic!=ai::worker::Magic) throw std::runtime_error("AI protocol magic mismatch");
        return reply;
    }

private:
    DWORD readSome(char* cursor,std::size_t bytes,Clock::time_point deadline,
                   const std::atomic<bool>* cancel,const char* timeout) {
        for(;;) {
            check(deadline,cancel,timeout);
            DWORD available=0;
            require(PeekNamedPipe(output.value,nullptr,0,nullptr,&available,nullptr),"AI process closed");
            if(!available) {
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
                continue;
            }
            DWORD count=0;
            const auto chunk=static_cast<DWORD>(std::min<std::size_t>(bytes,available));
            require(ReadFile(output.value,cursor,chunk,&count,nullptr),"AI response failed");
            if(!count) throw std::runtime_error("AI process closed");
            return count;
        }
    }

    void readExact(void* data,std::size_t bytes,Clock::time_point deadline,
                   const std::atomic<bool>* cancel,const char* timeout) {
        auto* cursor=static_cast<char*>(data);
        while(bytes) {
            const auto count=readSome(cursor,bytes,deadline,cancel,timeout);
            cursor+=count;
            bytes-=count;
        }
    }
};

NativeEngine::NativeEngine(std::filesystem::path workerDirectory,EngineModel model)
    : workerDirectory_(std::filesystem::absolute(workerDirectory)),model_(model) {}
NativeEngine::~NativeEngine()=default;

void NativeEngine::ensureReady(Clock::time_point deadline,const std::atomic<bool>* cancel) {
    check(deadline,cancel,initializationTimeout);
    if(process_ && process_->running()) return;
    process_.reset();
    previous_.clear();
    auto candidate=std::make_unique<Process>();
    if(model_==EngineModel::Rapfi) {
        candidate->start(workerDirectory_,L"pbrain-rapfi-windows-sse.exe");
        const auto read=[&] { return candidate->readRapfiLine(deadline,cancel,initializationTimeout); };
        const auto waitForOk=[&] { while(read()!="OK") {} };
        candidate->sendText("START 15\n");
        waitForOk();
        // START 不会加载权重。先在准备阶段走一手空盘，再重开，避免首手预算被模型冷启动吃掉。
        candidate->sendText("INFO rule 0\nINFO thread_num 1\nINFO pondering 0\n"
                            "INFO max_memory 134217728\nINFO timeout_match 0\nINFO timeout_turn 1\nBEGIN\n");
        for(;;) {
            Point p;
            if(!readPoint(read(),p)) continue;
            if(!p.isValid()) throw std::runtime_error("Invalid Rapfi warm-up move");
            break;
        }
        candidate->sendText("RESTART\n");
        waitForOk();
        candidate->sendText("INFO show_detail 2\n");
        process_=std::move(candidate);
        return;
    }
    candidate->start(workerDirectory_,L"gobang_search_worker.exe");
    ai::worker::Request request{};
    request.magic=ai::worker::Magic;
    request.version=ai::worker::Version;
    request.command=ai::worker::Command::Start;
    request.boardSize=static_cast<uint8_t>(BoardConst::SIZE);
    request.rule=0;
    request.threads=1;
    candidate->sendRequest(request);
    const auto reply=candidate->readReply(deadline,cancel,initializationTimeout);
    if(reply.type!=ai::worker::ReplyType::Ready || reply.status!=1)
        throw std::runtime_error("AI initialization failed");
    check(deadline,cancel,initializationTimeout);
    process_=std::move(candidate);
}

bool NativeEngine::prepare(const std::atomic<bool>* cancel) {
    try {
        ensureReady(Clock::now()+std::chrono::seconds(30),cancel);
        return true;
    } catch(const Interrupted&) {
        process_.reset();
        return false;
    }
}

EngineResult NativeEngine::thinkRapfi(const Board& board,long long budgetMs,Clock::time_point deadline,
                                     const std::atomic<bool>* cancel,const Progress& progress) {
    std::string command="INFO timeout_turn "+std::to_string(budgetMs)+"\nINFO time_left 2147483647\n";
    const auto& history=board.getHistory();
    if(history.empty()) command+="BEGIN\n";
    else {
        command+="BOARD\n";
        // BOARD 要按实战顺序回放，且 1 是引擎方，不固定等于黑方。
        const auto side=board.getCurrentPlayer();
        for(Point p:history)
            command+=std::to_string(p.x)+","+std::to_string(p.y)+(board.at(p)==side?",1\n":",2\n");
        command+="DONE\n";
    }
    process_->sendText(command);
    RapfiIteration pending,completed;
    bool primary=false;
    for(;;) {
        const auto line=process_->readRapfiLine(deadline,cancel,searchTimeout);
        const std::string_view text=line;
        if(text.substr(0,5)=="INFO ") {
            const auto split=text.find(' ',5);
            if(split==std::string_view::npos) continue;
            const auto key=text.substr(5,split-5), value=text.substr(split+1);
            // 只发布主变例的完整记录，避免把一层的深度和另一层的胜率拼在一起。
            if(key=="PV") {
                if(value=="DONE" && primary && pending.depth>=completed.depth &&
                   pending.depth>0 && pending.best.isValid() && board.at(pending.best)==Stone::Empty) {
                    completed=pending;
                    if(progress) progress(Point{},completed.depth,completed.winEstimate);
                }
                primary=value=="0";
                pending={};
            } else if(primary && key=="DEPTH") {
                int depth=0;
                if(readNumber(value,depth) && depth>0 && depth<=255) pending.depth=depth;
            } else if(primary && key=="WINRATE") {
                double chance=0;
                if(readNumber(value,chance) && std::isfinite(chance) && chance>=0 && chance<=1)
                    pending.winEstimate=static_cast<int>(std::lround(chance*100));
            } else if(primary && key=="BESTLINE") {
                readPoint(value.substr(0,value.find(' ')),pending.best);
            }
            continue;
        }
        Point p;
        if(!readPoint(text,p)) continue;
        if(!p.isValid() || board.at(p)!=Stone::Empty)
            throw std::runtime_error("Rapfi returned an illegal move");
        check(deadline,cancel,searchTimeout);
        EngineResult result;
        result.search.move=p;
        result.search.status=SearchStatus::Move;
        result.search.depth=completed.depth;
        if(p==completed.best) result.winEstimate=completed.winEstimate;
        return result;
    }
}

EngineResult NativeEngine::think(const Board& board,int budgetMs,const std::atomic<bool>* cancel,
                                 const Progress& progress) {
    EngineResult output;
    auto& result=output.search;
    if(budgetMs<=0) throw std::invalid_argument("AI think budget must be positive");
    const auto deadline=Clock::now()+std::chrono::milliseconds(budgetMs);
    const auto& history=board.getHistory();
    if(board.checkWin()!=Stone::Empty || history.size()==BoardConst::SIZE*BoardConst::SIZE) {
        result.status=SearchStatus::Terminal;
        return output;
    }
    try {
        check(deadline,cancel,searchTimeout);

        if(process_ && !previous_.empty() && (history.size()!=previous_.size()+1 ||
            !std::equal(previous_.begin(),previous_.end(),history.begin()))) process_.reset();
        ensureReady(deadline,cancel);

        check(deadline,cancel,searchTimeout);
        // 为子进程回包留余量，宿主仍按整手预算截止。
        const auto remaining=std::chrono::ceil<std::chrono::milliseconds>(deadline-Clock::now()).count();
        const auto reserve=model_==EngineModel::Rapfi
            ? std::clamp(budgetMs/10,120,750) : std::min(750,budgetMs/10);
        const auto requestBudget=std::max<long long>(1,remaining-reserve);
        if(model_==EngineModel::Rapfi) return thinkRapfi(board,requestBudget,deadline,cancel,progress);

        ai::worker::Request request{};
        request.magic=ai::worker::Magic;
        request.version=ai::worker::Version;
        request.command=ai::worker::Command::Search;
        request.boardSize=static_cast<uint8_t>(BoardConst::SIZE);
        request.rule=0;
        request.threads=1;
        request.rootProgress=progress?1:0;
        request.moveCount=static_cast<uint16_t>(history.size());
        request.budgetMs=static_cast<int32_t>(requestBudget);
        for(std::size_t i=0;i<history.size();++i)
            request.moves[i]={static_cast<int8_t>(history[i].x),
                              static_cast<int8_t>(history[i].y),
                              static_cast<uint8_t>(i%2==0?Stone::Black:Stone::White)};
        process_->sendRequest(request);

        const auto fail=[&](std::string_view message) {
            std::fprintf(stderr,"neural-defense: %.*s\n",static_cast<int>(message.size()),message.data());
            process_.reset();
            result.status=SearchStatus::Error;
            return output;
        };

        int lastDepth=0;
        for(;;) {
            const auto reply=process_->readReply(deadline,cancel,searchTimeout);
            if(reply.type==ai::worker::ReplyType::Progress) {
                const Point p(reply.x,reply.y);
                if(reply.depth<lastDepth || reply.depth>60 ||
                   (p.isValid() ? board.at(p)!=Stone::Empty : p!=Point{}))
                    return fail("Invalid AI root progress");
                lastDepth=reply.depth;
                if(progress) progress(p,reply.depth,std::nullopt);
                continue;
            }
            if(reply.type==ai::worker::ReplyType::Error)
                return fail(std::string_view(reply.error,strnlen(reply.error,sizeof(reply.error))));
            if(reply.type!=ai::worker::ReplyType::Result)
                return fail("Unexpected AI reply");
            if(reply.status!=static_cast<uint8_t>(SearchStatus::Move))
                return fail("AI returned no legal move");
            if(reply.reason>static_cast<uint8_t>(SearchReason::ThreatProof))
                return fail("Unknown AI search reason");

            const Point p(reply.x,reply.y);
            if(!p.isValid() || board.at(p)!=Stone::Empty)
                return fail("AI returned an illegal move");
            check(deadline,cancel,searchTimeout);

            result.move=p;
            result.status=SearchStatus::Move;
            result.depth=reply.depth;
            result.nodes=reply.nodes;
            result.elapsedMs=reply.elapsedMs;
            result.score=reply.score;
            result.provenPlies=reply.provenPlies;
            result.reason=static_cast<SearchReason>(reply.reason);
            previous_=history;
            previous_.push_back(p);
            return output;
        }
    } catch(const Interrupted&) {
        process_.reset();
        result.status=SearchStatus::Cancelled;
        return output;
    } catch(const std::exception& error) {
        std::fprintf(stderr,"%s: %s\n",model_==EngineModel::Rapfi?"Rapfi":"Alert Einstein",error.what());
        process_.reset();
        result.status=SearchStatus::Error;
        return output;
    } catch(...) {
        process_.reset();
        result.status=SearchStatus::Error;
        return output;
    }
}
