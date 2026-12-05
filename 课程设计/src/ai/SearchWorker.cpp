#include "ai/Search/AIEngine.h"
#include "ai/Search/ChallengerPolicy.h"
#include "ai/Search/Search.h"
#include "ai/Evaluator/NeuralBridge.h"
#include <array>
#include <charconv>
#include <chrono>
#include <filesystem>
#include <functional>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
class NeuralValueAdapter final : public NeuralLeafValue {
public:
    explicit NeuralValueAdapter(const std::filesystem::path& path)
        : handle_(gomoku_neural_open(path.c_str()),gomoku_neural_close) {
        if(!handle_) throw std::runtime_error("quantized weights could not be loaded");
    }

    int score(const Board& board) const override {
        std::array<unsigned char,225> moves;
        const auto& history=board.getHistory();
        for(std::size_t i=0;i<history.size();++i)
            moves[i]=static_cast<unsigned char>(history[i].x+15*history[i].y);
        NeuralResult raw{};

        if(!gomoku_neural_eval(handle_.get(),moves.data(),static_cast<unsigned>(history.size()),&raw))
            throw std::runtime_error("quantized inference failed");
        return raw.score;
    }
private:
    std::unique_ptr<NeuralHandle,void(*)(NeuralHandle*) noexcept> handle_;
};

bool triple(const std::string& line, Point& p, int& field) {
    std::istringstream row(line);
    char c,d;
    return (row>>p.x>>c>>p.y>>d>>field) && c==',' && d==',' && p.isValid() &&
           (field==1 || field==2) && (row>>std::ws).eof();
}
bool integer(const std::string& s,int& value) {
    const auto r=std::from_chars(s.data(),s.data()+s.size(),value);
    return r.ec==std::errc{} && r.ptr==s.data()+s.size();
}

int run() {
    NeuralValueAdapter valueModel("value-network.bin");
    auto options=challenger::productionOptions();
    options.neuralValue=&valueModel;
    options.neuralValueScale=4;
    options.neuralValueMargin=4028;
    int ms=60000;
    std::unique_ptr<AIEngine> engine;
    bool rootCleared=false;
    const std::function<void(Point,int)> rootProgress=[&](Point point,int completedDepth) {
        rootCleared=!point.isValid();
        std::cout<<"MESSAGE root "<<point.x<<' '<<point.y<<' '<<completedDepth<<'\n'<<std::flush;
    };
    for(std::string line;std::getline(std::cin,line);) {
        if(!line.empty() && line.back()=='\r') line.pop_back();
        if(line=="END") break;
        if(line=="START 15" || (line=="RESTART" && engine)) {
            engine=std::make_unique<AIEngine>();
            std::cout<<"OK\n"<<std::flush; continue;
        }
        if(line.rfind("INFO ",0)==0) {
            std::istringstream info(line.substr(5));
            std::string key,text; int value=0;
            info>>key>>text;
            if(key=="ui_root_progress") {
                if(text=="0" || text=="1") options.rootProgress=text=="1" ? &rootProgress : nullptr;
                else std::cout<<"ERROR unsupported configuration\n"<<std::flush;
                continue;
            }
            if(key=="timeout_turn" && integer(text,value) && value>0) ms=value;
            else if(key=="timeout_turn" || (key=="rule" && text!="0") ||
                    (key=="thread_num" && text!="1"))
                std::cout<<"ERROR unsupported configuration\n"<<std::flush;
            continue;
        }
        if(!engine || (line!="BOARD" && line!="BEGIN")) {
            std::cout<<"UNKNOWN unsupported command\n"<<std::flush; continue;
        }
        Board board;
        bool valid=true;
        if(line=="BOARD") {
            std::vector<Point> own,other;
            bool ended=false;
            while(std::getline(std::cin,line)) {
                if(!line.empty() && line.back()=='\r') line.pop_back();
                if(line=="DONE") { ended=true; break; }
                Point p; int field=0;
                if(!triple(line,p,field) || own.size()+other.size()>=225) valid=false;
                else (field==1 ? own : other).push_back(p);
            }
            // 协议编号 1 表示搜索方，不固定为黑棋。
            valid=valid && ended && (own.size()==other.size() || own.size()+1==other.size());
            const auto& black=own.size()==other.size()?own:other;
            const auto& white=own.size()==other.size()?other:own;
            for(std::size_t i=0;valid && i<black.size();++i) {
                valid=board.place(black[i],Stone::Black);
                if(valid && i<white.size()) valid=board.place(white[i],Stone::White);
            }
        }
        if(!valid || board.checkWin()!=Stone::Empty || board.getHistory().size()==225) {
            std::cout<<"ERROR invalid position\n"<<std::flush; continue;
        }
        rootCleared=false;
        const auto start=std::chrono::steady_clock::now();
        const auto result=engine->think(board,ms,nullptr,options);
        const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now()-start).count();

        if(options.rootProgress && !rootCleared) rootProgress(Point{},0);
        if(result.status!=SearchStatus::Move || !result.move.isValid() || board.at(result.move)!=Stone::Empty)
            std::cout<<"ERROR engine returned no legal move\n";
        else std::cout<<"MESSAGE local "<<result.depth<<' '<<result.nodes<<' '<<elapsed<<' '
                      <<searchReasonName(result.reason)<<' '<<result.score<<' '<<result.provenPlies
                      <<'\n'<<result.move.x<<','<<result.move.y<<'\n';
        std::cout<<std::flush;
    }
    return 0;
}
}

int main() {
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    try {
        return run();
    } catch(const std::exception& error) {
        std::cout<<"ERROR "<<error.what()<<'\n'<<std::flush;
        return 1;
    }
}
