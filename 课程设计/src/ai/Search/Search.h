#pragma once
#include "core/Board.h"
#include "ai/Evaluator/Evaluator.h"
#include "ai/Tactics/MoveGen.h"
#include "TranspositionTable.h"
#include <chrono>
#include <atomic>
#include <array>
#include <string_view>
#include <vector>
#ifdef GOMOKU_UI_ROOT_PROGRESS
#include <functional>
#endif

enum class SearchReason { Normal, Opening, ImmediateWin, ForcedDefense, MultipleThreatLoss, Fallback, VCFProof, ThreatProof };
enum class SearchStatus { Unavailable, Move, Terminal, Cancelled, NoLegalMove, Error };

// 协议使用固定名称，不随界面文案改动；名称只在这里维护一份。
struct SearchReasonInfo { SearchReason reason; const char* name; };
inline constexpr SearchReasonInfo searchReasonTable[] = {
    {SearchReason::Normal,"normal"},
    {SearchReason::Opening,"opening"},
    {SearchReason::ImmediateWin,"immediate_win"},
    {SearchReason::ForcedDefense,"forced_defense"},
    {SearchReason::MultipleThreatLoss,"multiple_threat_loss"},
    {SearchReason::Fallback,"fallback"},
    {SearchReason::VCFProof,"vcf_proof"},
    {SearchReason::ThreatProof,"threat_proof"},
};
inline const char* searchReasonName(SearchReason reason) {
    for(const auto& entry:searchReasonTable)
        if(entry.reason==reason) return entry.name;
    return "unknown";
}
inline bool parseSearchReason(std::string_view name,SearchReason& reason) {
    for(const auto& entry:searchReasonTable)
        if(name==entry.name) { reason=entry.reason; return true; }
    return false;
}
inline const char* searchStatusName(SearchStatus status) {
    switch(status) {
        case SearchStatus::Unavailable: return "unavailable";
        case SearchStatus::Move: return "move";
        case SearchStatus::Terminal: return "terminal";
        case SearchStatus::Cancelled: return "cancelled";
        case SearchStatus::NoLegalMove: return "no_legal_move";
        case SearchStatus::Error: return "error";
    }
    return "unknown";
}

using IterationStop=bool(*)(long long,long long,long long,long long,long long);
using QuietReduction=int(*)(int,int);
#ifdef GOMOKU_NEURAL_VALUE
struct NeuralLeafValue {
    virtual int score(const Board&) const=0;
protected:
    ~NeuralLeafValue()=default;
};
#endif
struct SearchResult {
    Point move;
    int score=0;
    int depth=0;
    long long nodes=0;
    SearchReason reason=SearchReason::Normal;
    SearchStatus status=SearchStatus::Unavailable;
    long long elapsedMs=0;
    int provenPlies=0;
};
struct SearchOptions {
    int maxDepth=10;
    bool pvs=true;
    bool heuristics=true;
    bool rootOrdering=true;
    int rootCandidates=16;
    bool quiescence=true;
    int quiescenceDepth=4;
    bool vcf=true;
    int vcfMaxAttackMoves=8;
    int vcfWorkUnits=30000;
    int vcfTimeBudgetMs=100;
    bool rankVCFAttacks=false;
    bool threatEvasion=false;
    bool retainFourThreeReply=true;
    bool retainForcingFours=false;
    bool defendOpenFour=false;
    bool tacticalDefense=false;
    bool initiativePicker=false;
    bool hybridTactics=false;
    bool proveAttack=false, filterDefense=false;
    int threatMs=500;
    IterationStop stopBeforeNext=nullptr;
    QuietReduction reduceQuiet=nullptr;
    int reductionLimit=2;
#ifdef GOMOKU_UI_ROOT_PROGRESS
    const std::function<void(Point,int)>* rootProgress=nullptr;
#endif
#ifdef GOMOKU_NEURAL_VALUE
    const NeuralLeafValue* neuralValue=nullptr;
    int neuralValueScale=1, neuralValueMargin=0;
#endif
};
struct RootSearchPlan {
    std::chrono::steady_clock::time_point deadline;
    MoveMask allowed;
};
class Searcher {
public:
    Searcher(Evaluator& evaluator,MoveGenerator& moveGen);
    SearchResult search(const Board& board,Stone color,int timeLimitMs,const std::atomic<bool>* cancel=nullptr,
                        SearchOptions options=SearchOptions{},const RootSearchPlan* plan=nullptr);
private:
    int negamax(Board& board,Stone color,int depth,int alpha,int beta,int ply,bool extended=false);
    int quiesce(Board& board,Stone color,int alpha,int beta,int ply,int remaining);
    int leafScore(Board& board,Stone color,int alpha,int beta);
    int childScore(Board& board,Stone color,int depth,int alpha,int beta,int ply,bool first,bool extended=false);
    void orderMoves(const Board& board,std::vector<Point>& moves,Stone color,int ply,Point ttMove,
                    bool generated=false,const MoveMask* priority=nullptr,
                    InitiativePhase phase=InitiativePhase::Ordinary);
    void recordCutoff(Point move,Stone color,int depth,int ply);
    bool expired();
    Evaluator& evaluator_;
    MoveGenerator& moveGen_;
    TranspositionTable tt_;
    long long nodes_=0;
    std::chrono::steady_clock::time_point deadline_;
    bool timeUp_=false;
    const std::atomic<bool>* cancel_=nullptr;
    SearchOptions options_;
    int ttQuiescenceDepth_=-1;
    QuietReduction ttReduction_=nullptr;
    int ttReductionLimit_=0;
    std::array<std::array<Point,2>,64> killers_{};
    std::array<std::array<int,225>,2> history_{};
#ifdef GOMOKU_UI_ROOT_PROGRESS
    Point activeRoot_, reportedRoot_;
    int completedDepth_=0, reportedDepth_=0;
    std::chrono::steady_clock::time_point nextRootReport_{};
#endif
#ifdef GOMOKU_NEURAL_VALUE
    const NeuralLeafValue* ttNeuralValue_=nullptr;
    int ttNeuralScale_=1, ttNeuralMargin_=0;
#endif
};
