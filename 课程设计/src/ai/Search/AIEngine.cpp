#include "AIEngine.h"
#include "ai/Tactics/WinningPoints.h"
#include <algorithm>
#include <chrono>

namespace {
constexpr int Side=BoardConst::SIZE;
constexpr int Cells=Side*Side;

int firstPoint(const std::bitset<Cells>& mask) {
    for(int i=0;i<Cells;++i)
        if(mask.test(i)) return i;
    return -1;
}
}

AIEngine::AIEngine()
    : moveGen_(evaluator_), searcher_(evaluator_, moveGen_), vcfSearcher_(evaluator_), threatSearcher_(evaluator_) {}

SearchResult AIEngine::think(const Board& board,int timeLimitMs,const std::atomic<bool>* cancel,const SearchOptions& options) {
    const auto start=std::chrono::steady_clock::now();
    const auto total=std::chrono::milliseconds(std::max(1,timeLimitMs));
    const auto deadline=start+total;
    auto cancelled=[] { SearchResult r; r.status=SearchStatus::Cancelled; return r; };
    const auto isCancelled=[&] { return cancel && cancel->load(); };
    if(isCancelled()) return cancelled();
    const auto& history=board.getHistory();
    if(board.checkWin()!=Stone::Empty || history.size()==Cells) {
        SearchResult r; r.status=SearchStatus::Terminal; return r;
    }
    if(history.empty()) return {Point(7,7),0,1,1,SearchReason::Opening,SearchStatus::Move};
    const Stone current=board.getCurrentPlayer();
    const Stone opponent=current==Stone::Black?Stone::White:Stone::Black;
    const tactical_detail::WinningPoints points(board);

    const int ownWin=firstPoint(points.find(current));
    if(isCancelled()) return cancelled();
    if(ownWin>=0) {

        return {Point(ownWin%Side,ownWin/Side),SearchScore::Mate-1,1,0,
                SearchReason::ImmediateWin,SearchStatus::Move};
    }
    const auto opponentWins=points.find(opponent);
    if(isCancelled()) return cancelled();
    const auto threatCount=opponentWins.count();
    if(threatCount==1) {
        const int blockId=firstPoint(opponentWins);
        const Point block(blockId%Side,blockId/Side);
        Board probe=board;
        probe.place(block,current);
        int defendedScore=evaluator_.evaluateFull(probe,current);
        if(isCancelled()) return cancelled();
        return {block,defendedScore,1,0,SearchReason::ForcedDefense,SearchStatus::Move};
    }
    if(options.hybridTactics && options.vcf) {
        const auto tactics=threatSearcher_.run(board,current,options.vcfMaxAttackMoves,
                      options.vcfWorkUnits,start+total/4,cancel);
        if(isCancelled()) return cancelled();
        if(tactics.win.isValid()) {
            SearchResult r{tactics.win,SearchScore::Mate-tactics.matePlies,0,
                           tactics.nodes,SearchReason::ThreatProof,SearchStatus::Move};
            r.provenPlies=tactics.matePlies;
            return r;
        }
        const RootSearchPlan plan{deadline,tactics.defenses};
        auto result=searcher_.search(board,current,timeLimitMs,cancel,options,&plan);
        result.nodes+=tactics.nodes;
        if(threatCount>1 && result.status==SearchStatus::Move) {
            result.score=-SearchScore::Mate+2;
            result.reason=SearchReason::MultipleThreatLoss;
        }
        return result;
    }
    ThreatResult extra;
    if((options.proveAttack || options.filterDefense) && options.threatMs>0) {
        const auto stageStart=std::chrono::steady_clock::now();
        const auto stop=std::min(start+total/4,stageStart+std::chrono::milliseconds(options.threatMs));
        extra=threatSearcher_.run(board,current,6,options.vcfWorkUnits,stop,cancel,options.proveAttack,options.filterDefense);
        const auto finish=std::chrono::steady_clock::now();
        if(isCancelled()) return cancelled();

        if(finish>=stop) { extra.win={}; extra.matePlies=0; }
        if(extra.win.isValid()) {
            SearchResult r{extra.win,SearchScore::Mate-extra.matePlies,0,extra.nodes,
                           SearchReason::ThreatProof,SearchStatus::Move};
            r.provenPlies=extra.matePlies;
            return r;
        }
    }
    const auto remaining=std::chrono::duration_cast<std::chrono::milliseconds>(deadline-std::chrono::steady_clock::now()).count();
    if(options.vcf && remaining>0) {
        VCFOptions vcfOptions;
        vcfOptions.maxAttackMoves=options.vcfMaxAttackMoves;
        vcfOptions.maxWorkUnits=options.vcfWorkUnits;
        vcfOptions.timeBudgetMs=std::min(options.vcfTimeBudgetMs,static_cast<int>(remaining));
        vcfOptions.rankAttacks=options.rankVCFAttacks;
        const auto vcf=vcfSearcher_.find(board,current,vcfOptions,cancel);
        if(vcf.status==VCFStatus::Proven && vcf.move.isValid()) {
            SearchResult r{vcf.move,SearchScore::Mate-vcf.provenPlies,0,
                           vcf.nodes+extra.nodes,SearchReason::VCFProof,SearchStatus::Move};
            r.provenPlies=vcf.provenPlies;
            return r;
        }
        if(isCancelled()) return cancelled();
    }
    const RootSearchPlan plan{deadline,extra.defenses};
    SearchResult result=searcher_.search(board,current,timeLimitMs,cancel,options,&plan);
    result.nodes+=extra.nodes;
    if(threatCount>1 && result.status==SearchStatus::Move) {
        result.score=-SearchScore::Mate+2; result.reason=SearchReason::MultipleThreatLoss;
    }
    return result;
}
