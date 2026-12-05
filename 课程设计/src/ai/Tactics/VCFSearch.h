#pragma once
#include "ai/Evaluator/Evaluator.h"
#include <chrono>
#include <atomic>
#include <vector>

namespace tactical_detail { class WinningPoints; }
enum class VCFStatus { NotProven, Proven, Aborted };

struct VCFOptions {
    int maxAttackMoves=8;
    int maxWorkUnits=30000;
    int timeBudgetMs=100;
    bool rankAttacks=false;
};

struct VCFResult {
    VCFStatus status=VCFStatus::NotProven;
    Point move;
    int attackMoves=0;
    int provenPlies=0;  // 双方各落一子算一个半回合，与 SearchResult::provenPlies 一致
    long long nodes=0;
    long long workUnits=0;
};


class VCFSearcher {
public:
    explicit VCFSearcher(Evaluator& evaluator);
    VCFResult find(const Board& board,Stone attacker,VCFOptions options=VCFOptions{},
                   const std::atomic<bool>* cancel=nullptr);
private:
    bool prove(Board& board,tactical_detail::WinningPoints& points,Stone attacker,int remaining,
               Point rootMove,int attackPly,Point& provenMove,int& provenAttackMoves);
    bool winningPoints(const Board& board,const tactical_detail::WinningPoints& points,Stone color,
                       std::vector<Point>& wins);
    bool tick();
    bool stopped();
    bool interrupted();
    Evaluator& evaluator_;
    VCFOptions options_;
    const std::atomic<bool>* cancel_=nullptr;
    std::chrono::steady_clock::time_point deadline_;
    VCFResult result_;
    bool aborted_=false;
};
