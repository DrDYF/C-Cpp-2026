#include "NeuralBridge.h"
#include "../Neural/NeuralBoard.h"
#include "../Neural/NeuralNetwork.h"
#include <array>
#include <cmath>
#include <filesystem>

namespace Config {

float ScalingFactor = 200.0f;
Eval EVALS[RULE_NB + 1][PCODE_NB]{};
Pattern4Score P4SCORES[RULE_NB + 1][PCODE_NB]{};
CandidateRange DefaultCandidateRange = CandidateRange::SQUARE3_LINE4;
}

struct NeuralHandle {
    static constexpr int Size=15;
    Board board{Size};
    Evaluation::quantized::Evaluator evaluator;
    std::array<unsigned char,Size*Size> history{};
    unsigned length=0;

    explicit NeuralHandle(const std::filesystem::path& weights)
        : evaluator(Size,FREESTYLE,Numa::DefaultNumaNodeId,weights,weights) {
        board.newGame<FREESTYLE>();
        evaluator.initEmptyBoard();
    }
};

NeuralHandle* gomoku_neural_open(const wchar_t* weights) noexcept {
    try {
        if(!weights || !*weights) return nullptr;
        return new NeuralHandle(weights);
    } catch(...) {
        return nullptr;
    }
}

void gomoku_neural_close(NeuralHandle* handle) noexcept { delete handle; }

int gomoku_neural_eval(NeuralHandle* h,const unsigned char* moves,unsigned n,NeuralResult* result) noexcept {
    if(!h || !result || n>=h->history.size() || (n && !moves)) return 0;
    try {
        // 只回退并重走分叉后的着法，共同前缀不用重算。
        unsigned common=0;
        while(common<h->length && common<n && moves[common]==h->history[common]) ++common;
        while(h->length>common) {
            const auto p=h->board.getLastMove();
            h->board.undo<FREESTYLE,Board::MoveType::NO_EVAL>();
            h->evaluator.afterUndo(h->board,p);
            --h->length;
        }
        for(;h->length<n;++h->length) {
            const int id=moves[h->length];
            if(id>=NeuralHandle::Size*NeuralHandle::Size) return 0;
            const Pos p(id%NeuralHandle::Size,id/NeuralHandle::Size);
            if(h->board.get(p)!=EMPTY) return 0;
            h->evaluator.beforeMove(h->board,p);
            h->board.move<FREESTYLE,Board::MoveType::NO_EVAL>(p);
            h->history[h->length]=static_cast<unsigned char>(id);
        }
        const auto v=h->evaluator.evaluateValue(h->board,Evaluation::ACC_LEVEL_BEST);
        if(!std::isfinite(v.win()) || !std::isfinite(v.loss()) || !std::isfinite(v.draw())) return 0;
        *result={int(v.value()),v.win(),v.loss(),v.draw()};
        return 1;
    } catch(...) {
        return 0;
    }
}
