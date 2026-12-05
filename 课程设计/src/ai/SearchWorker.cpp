#include "ai/Search/AIEngine.h"
#include "ai/Search/ChallengerPolicy.h"
#include "ai/Search/Search.h"
#include "ai/Evaluator/NeuralBridge.h"
#include "ai/WorkerProtocol.h"

#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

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
            moves[i]=static_cast<unsigned char>(history[i].x+BoardConst::SIZE*history[i].y);
        NeuralResult raw{};
        if(!gomoku_neural_eval(handle_.get(),moves.data(),static_cast<unsigned>(history.size()),&raw))
            throw std::runtime_error("quantized inference failed");
        return raw.score;
    }

private:
    std::unique_ptr<NeuralHandle,void(*)(NeuralHandle*) noexcept> handle_;
};

class WorkerServer {
public:
    explicit WorkerServer(const std::filesystem::path& weights)
        : valueModel_(weights)
        , options_(challenger::productionOptions()) {
        options_.neuralValue=&valueModel_;
        options_.neuralValueScale=4;
        options_.neuralValueMargin=4028;
    }

    int run() {
        for(;;) {
            ai::worker::Request request{};
            if(!readExact(&request,sizeof(request))) return 0;
            if(request.magic!=ai::worker::Magic || request.version!=ai::worker::Version) {
                sendError("protocol version mismatch");
                return 1;
            }
            try {
                switch(request.command) {
                    case ai::worker::Command::Start: handleStart(request); break;
                    case ai::worker::Command::Search: handleSearch(request); break;
                    case ai::worker::Command::Quit: return 0;
                    default: sendError("unsupported command"); break;
                }
            } catch(const std::exception& error) {
                sendError(error.what());
            }
        }
    }

private:
    bool readExact(void* data,std::size_t bytes) {
        auto* cursor=static_cast<char*>(data);
        const auto input=GetStdHandle(STD_INPUT_HANDLE);
        while(bytes) {
            DWORD count=0;
            if(!ReadFile(input,cursor,static_cast<DWORD>(bytes),&count,nullptr) || !count)
                return false;
            cursor+=count;
            bytes-=count;
        }
        return true;
    }

    bool writeExact(const void* data,std::size_t bytes) {
        const auto* cursor=static_cast<const char*>(data);
        const auto output=GetStdHandle(STD_OUTPUT_HANDLE);
        while(bytes) {
            DWORD written=0;
            if(!WriteFile(output,cursor,static_cast<DWORD>(bytes),&written,nullptr) || !written)
                return false;
            cursor+=written;
            bytes-=written;
        }
        return true;
    }

    void sendReply(const ai::worker::Reply& reply) {
        auto copy=reply;
        copy.magic=ai::worker::Magic;
        if(!writeExact(&copy,sizeof(copy))) throw std::runtime_error("worker output closed");
    }

    void sendReady() {
        ai::worker::Reply reply{};
        reply.type=ai::worker::ReplyType::Ready;
        reply.status=1;
        sendReply(reply);
    }

    void sendError(const char* text) {
        ai::worker::Reply reply{};
        reply.type=ai::worker::ReplyType::Error;
        std::snprintf(reply.error,sizeof(reply.error),"%s",text?text:"worker error");
        sendReply(reply);
    }

    void sendProgress(Point point,int depth) {
        ai::worker::Reply reply{};
        reply.type=ai::worker::ReplyType::Progress;
        reply.x=point.isValid()?static_cast<int8_t>(point.x):-1;
        reply.y=point.isValid()?static_cast<int8_t>(point.y):-1;
        reply.depth=static_cast<int16_t>(depth);
        sendReply(reply);
    }

    void handleStart(const ai::worker::Request& request) {
        if(request.boardSize!=BoardConst::SIZE || request.rule!=0 || request.threads!=1) {
            sendError("unsupported worker configuration");
            return;
        }
        engine_=std::make_unique<AIEngine>();
        rootCleared_=false;
        sendReady();
    }

    void handleSearch(const ai::worker::Request& request) {
        if(!engine_) { sendError("search before start"); return; }
        if(request.moveCount>225) { sendError("invalid move count"); return; }

        Board board;
        for(std::size_t i=0;i<request.moveCount;++i) {
            const auto& move=request.moves[i];
            const auto side=i%2==0?Stone::Black:Stone::White;
            if(move.side!=static_cast<uint8_t>(side) ||
               !board.place(Point(move.x,move.y),side)) {
                sendError("invalid position");
                return;
            }
        }
        if(board.checkWin()!=Stone::Empty || board.getHistory().size()==225) {
            sendError("terminal position");
            return;
        }

        rootCleared_=false;
        rootProgress_=[this](Point point,int depth) {
            rootCleared_=!point.isValid();
            sendProgress(point,depth);
        };
        options_.rootProgress=request.rootProgress?&rootProgress_:nullptr;

        const auto start=std::chrono::steady_clock::now();
        const auto result=engine_->think(board,request.budgetMs,nullptr,options_);
        const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now()-start).count();

        if(options_.rootProgress && !rootCleared_) sendProgress(Point{},0);
        if(result.status!=SearchStatus::Move || !result.move.isValid() || board.at(result.move)!=Stone::Empty) {
            sendError("engine returned no legal move");
            return;
        }

        ai::worker::Reply reply{};
        reply.type=ai::worker::ReplyType::Result;
        reply.status=static_cast<uint8_t>(result.status);
        reply.reason=static_cast<uint8_t>(result.reason);
        reply.x=static_cast<int8_t>(result.move.x);
        reply.y=static_cast<int8_t>(result.move.y);
        reply.depth=static_cast<int16_t>(result.depth);
        reply.score=result.score;
        reply.provenPlies=result.provenPlies;
        reply.nodes=result.nodes;
        reply.elapsedMs=elapsed;
        sendReply(reply);
    }

    NeuralValueAdapter valueModel_;
    SearchOptions options_;
    std::unique_ptr<AIEngine> engine_;
    std::function<void(Point,int)> rootProgress_;
    bool rootCleared_=false;
};

} // namespace

int main() {
    try {
        WorkerServer server("value-network.bin");
        return server.run();
    } catch(...) {
        return 1;
    }
}
