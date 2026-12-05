#pragma once
#include "core/Board.h"
#include "Pattern.h"
#include <array>
#include <vector>

struct MoveThreat {
    bool five=false;
    int fours=0, openFours=0, threes=0;
    bool forcing() const { return five || fours>0; }
    bool decisiveThreat() const { return openFours>0 || fours>1 || (fours>0 && threes>0); }
};
struct LandingAnalysis {
    int score;
    bool five;
    std::uint8_t fours,openFours,threes;
};
using MoveAnalysis=std::array<LandingAnalysis,2>;

// 0 己方成五、1 对方成五、2 对方冲四、3 己方冲四、4 普通；候选生成与根节点排序共用。
inline int structuralTier(const MoveAnalysis& analysis,int own) {
    return analysis[own].five ? 0 : analysis[1-own].five ? 1 :
           analysis[1-own].fours>0 ? 2 : analysis[own].fours>0 ? 3 : 4;
}

inline int combineScore(int attack,int defense) {
    return attack+defense*11/10;
}
class Evaluator {
public:
    Evaluator();
    int evaluate(const Board& board,Stone color);
    int evaluateFull(const Board& board,Stone color) const;
    int evaluateMove(const Board& board,Point p,Stone color);
    const MoveAnalysis& analyzeMove(const Board& board,Point p);
    std::array<int,2> evaluateMovePair(const Board& board,Point p);
    std::vector<Point> collectCandidateScores(const Board& board,std::array<std::array<int,2>,225>& scores);
    std::array<MoveThreat,2> moveThreats(const Board& board,Point p);
    void beginPosition(const Board& board);
    void makeMove(const Board& board,Point p);
    void unmakeMove();
private:
    friend class MoveGenerator;
    friend class Searcher;
    const MoveAnalysis& readGeneratedAnalysis(const Board& board,Point p) {
        if(!p.isValid()) return analyzeMove(board,p);
        const int id=pointToId(p);
        if(!moveCacheValid_ || moveHash_!=board.getHash() || moveValid_[id]!=0xF)
            return analyzeMove(board,p);
        return moveAnalysis_[id];
    }
    template<class Visitor>
    void forEachCandidateAnalysis(const Board& board,Visitor&& visit) {
        bool synced=false;
        board.forEachCandidate([&](Point p) {
            if(board.at(p)!=Stone::Empty) return;
            if(!synced) { syncMoveCache(board); synced=true; }
            visit(p,analyzeEmptySynced(board,p));
        });
    }
    int lineScore(const Board& board,int id,Stone color) const;
    int evaluateColor(const Board& board,Stone color) const;
    const MoveAnalysis& analyzeEmptySynced(const Board& board,Point p);
    void syncMoveCache(const Board& board);
    void invalidateMoveCache(Point p);
    struct Undo {
        std::array<int,4> ids;
        std::array<std::array<int,2>,4> scores;
        std::array<int,2> totals;
        uint64_t hash;
        Point move;
    };
    std::array<std::array<int,2>,88> scores_{};
    std::array<int,2> totals_{};
    std::vector<Undo> undo_;
    uint64_t hash_=0;
    bool valid_=false;
    std::array<std::array<std::array<ShapeType,2>,4>,225> moveShapes_{};
    std::array<uint8_t,225> moveValid_{};
    std::array<MoveAnalysis,225> moveAnalysis_{};
    uint64_t moveHash_=0;
    bool moveCacheValid_=false;
    PatternRecognizer pattern_;
};
