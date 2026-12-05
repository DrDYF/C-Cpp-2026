#include "AIEngine.h"
#include "ai/ATK&DEF/WinningPoints.h"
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

SearchResult AIEngine::think(const Board& board,int timeLimitMs,const std::atomic<bool>* cancel,SearchOptions options) {
    const auto start=std::chrono::steady_clock::now();
    const auto total=std::chrono::milliseconds(std::max(1,timeLimitMs));
    const auto deadline=start+total;
    auto cancelled=[] { SearchResult r; r.status=SearchStatus::Cancelled; return r; };
    if(cancel && cancel->load()) return cancelled();
    const auto& history=board.getHistory();
    if(board.checkWin()!=Stone::Empty || history.size()==Cells) {
        SearchResult r; r.status=SearchStatus::Terminal; return r;
    }
    if(history.empty()) return {Point(7,7),0,1,1,SearchReason::Opening,SearchStatus::Move};
    const Stone current=board.getCurrentPlayer();
    const Stone opponent=current==Stone::Black?Stone::White:Stone::Black;
    const tactical_detail::WinningPoints points(board);
    // 先判我方能否直接成五，再看是否必须防守。
    const int ownWin=firstPoint(points.find(current));
    if(cancel && cancel->load()) return cancelled();
    if(ownWin>=0) {

        long long tacticalNodes=ownWin+1;
        for(Point p:history)
            if(p.y*Side+p.x<ownWin) --tacticalNodes;
        return {Point(ownWin%Side,ownWin/Side),SearchScore::Mate-1,1,tacticalNodes,
                SearchReason::ImmediateWin,SearchStatus::Move};
    }
    const auto opponentWins=points.find(opponent);
    if(cancel && cancel->load()) return cancelled();
    const auto threatCount=opponentWins.count();
    const long long tacticalNodes=2*(Cells-static_cast<long long>(history.size()));
    if(threatCount==1) {
        const int blockId=firstPoint(opponentWins);
        const Point block(blockId%Side,blockId/Side);
        Board probe=board;
        probe.place(block,current);
        int defendedScore=evaluator_.evaluateFull(probe,current);
        if(cancel && cancel->load()) return cancelled();
        return {block,defendedScore,1,tacticalNodes,SearchReason::ForcedDefense,SearchStatus::Move};
    }
    if(options.hybridTactics && options.vcf) {
        const auto tactics=threatSearcher_.run(board,current,options.vcfMaxAttackMoves,
                      options.vcfWorkUnits,start+total/4,cancel);
        if(cancel && cancel->load()) return cancelled();
        if(tactics.win.isValid()) {

            return {tactics.win,SearchScore::Mate-tactics.matePlies,(tactics.matePlies+1)/2,
                    tacticalNodes+tactics.nodes,SearchReason::ThreatProof,SearchStatus::Move};
        }
        const RootSearchPlan plan{deadline,tactics.defenses};
        auto result=searcher_.search(board,current,timeLimitMs,cancel,options,&plan);
        result.nodes+=tacticalNodes+tactics.nodes;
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
        if(cancel && cancel->load()) return cancelled();

        if(finish>=stop) { extra.win={}; extra.matePlies=0; }
        if(extra.win.isValid()) {
            SearchResult r{extra.win,SearchScore::Mate-extra.matePlies,0,tacticalNodes+extra.nodes,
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
        if(vcf.status==VCFStatus::Proven && vcf.move.isValid())
            return {vcf.move,SearchScore::Mate-vcf.attackMoves,vcf.attackMoves,
                    tacticalNodes+vcf.nodes+extra.nodes,SearchReason::VCFProof,SearchStatus::Move};
        if(cancel && cancel->load()) return cancelled();
    }
    const RootSearchPlan plan{deadline,extra.defenses};
    SearchResult result=searcher_.search(board,current,timeLimitMs,cancel,options,&plan);
    result.nodes+=tacticalNodes+extra.nodes;
    if(threatCount>1 && result.status==SearchStatus::Move) {
        result.score=-SearchScore::Mate+2; result.reason=SearchReason::MultipleThreatLoss;
    }
    return result;
}
