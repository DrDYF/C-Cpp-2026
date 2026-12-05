#include "VCFSearch.h"
#include "WinningPoints.h"
#include "ai/Evaluator/Pattern.h"
#include <algorithm>

VCFSearcher::VCFSearcher(Evaluator& evaluator):evaluator_(evaluator) {}

bool VCFSearcher::interrupted() {
    return (cancel_ && cancel_->load()) || std::chrono::steady_clock::now()>=deadline_;
}

bool VCFSearcher::stopped() {
    if(aborted_) return true;
    if(result_.workUnits>=options_.maxWorkUnits || interrupted()) {
        aborted_=true;
        return true;
    }
    return false;
}

bool VCFSearcher::tick() {
    if(stopped()) return false;
    ++result_.workUnits;
    return true;
}

bool VCFSearcher::winningPoints(const Board& board,const tactical_detail::WinningPoints& points,
                               Stone color,std::vector<Point>& wins) {
    wins.clear();
    const auto mask=points.find(color);
    long long count=0;
    board.forEachCandidate([&](Point p) {
        ++count;
        if(mask.test(p.y*BoardConst::SIZE+p.x)) wins.push_back(p);
    });

    const auto allowed=std::min<long long>(options_.maxWorkUnits-result_.workUnits,count);
    result_.workUnits+=allowed;
    if(allowed!=count || interrupted()) {
        aborted_=true;
        return false;
    }
    return true;
}

bool VCFSearcher::prove(Board& board,tactical_detail::WinningPoints& points,Stone attacker,
                        int remaining,Point rootMove,int attackPly,Point& provenMove,int& provenAttackMoves) {
    if(!tick()) return false;
    ++result_.nodes;

    if(attackPly>=options_.maxAttackMoves) return false;
    std::vector<Point> immediateWins;
    if(!winningPoints(board,points,attacker,immediateWins)) return false;
    if(!immediateWins.empty()) {
        provenMove=rootMove.isValid()?rootMove:immediateWins.front();
        provenAttackMoves=attackPly+1;
        return true;
    }
    if(remaining<=0) return false;

    const Stone defender=attacker==Stone::Black?Stone::White:Stone::Black;
    std::vector<Point> candidates;
    const int attackIndex=attacker==Stone::Black?0:1;
    if(options_.rankAttacks) {
        struct RankedAttack { Point move; int tier,score; };
        std::vector<RankedAttack> ranked;
        const auto launches=points.fourLaunches(attacker);
        if(interrupted()) { aborted_=true; return false; }
        for(int id=0;id<tactical_detail::Size*tactical_detail::Size;++id) if(launches.test(id)) {
            if(!tick()) return false;
            const Point p{id%tactical_detail::Size,id/tactical_detail::Size};
            const auto& shape=evaluator_.analyzeMove(board,p)[attackIndex];

            const int tier=shape.openFours || shape.fours>1 ? 0 : shape.threes>0 ? 1 : 2;
            ranked.push_back({p,tier,shape.score});
        }
        std::stable_sort(ranked.begin(),ranked.end(),[](const RankedAttack& a,const RankedAttack& b) {
            return a.tier!=b.tier ? a.tier<b.tier : a.score>b.score;
        });
        candidates.reserve(ranked.size());
        for(const auto& attack:ranked) candidates.push_back(attack.move);
    } else {
        board.appendCandidates(candidates);
    }
    for(Point attack:candidates) {
        if(!tick()) return false;
        if(!options_.rankAttacks && evaluator_.evaluateMovePair(board,attack)[attackIndex]<ShapeScore::BLOCKED_FOUR)
            continue;
        if(!board.place(attack,attacker)) continue;
        points.update(attack,attacker,true);

        bool proof=false;
        int nextPly=attackPly+1;
        if(board.checkWin()==attacker) {
            proof=true;
        } else {
            std::vector<Point> defenderWins, attackerWins;
            // 守方能先成五，这手冲四就不能证明取胜。
            if(winningPoints(board,points,defender,defenderWins) &&
               winningPoints(board,points,attacker,attackerWins) &&
               defenderWins.empty() && !attackerWins.empty()) {
                if(attackerWins.size()>=2) {
                    // 当前手制造两个以上成五点：守方挡一个，攻方还要再落一子成五。
                    proof=true;
                    nextPly=attackPly+2;
                } else if(remaining>1) {

                    const Point block=attackerWins.front();
                    if(board.place(block,defender)) {
                        points.update(block,defender,true);
                        if(board.checkWin()!=defender)
                            proof=prove(board,points,attacker,remaining-1,
                                        rootMove.isValid()?rootMove:attack,
                                        attackPly+1,provenMove,provenAttackMoves);
                        points.update(block,defender,false);
                        board.undo();
                    }
                }
            }
        }
        points.update(attack,attacker,false);
        board.undo();
        if(aborted_) return false;
        if(proof) {
            if(!provenMove.isValid()) provenMove=rootMove.isValid()?rootMove:attack;
            if(provenAttackMoves==0) provenAttackMoves=nextPly;
            return true;
        }
    }
    return false;
}

VCFResult VCFSearcher::find(const Board& source,Stone attacker,VCFOptions options,
                            const std::atomic<bool>* cancel) {
    result_=VCFResult{};
    options_=options;
    options_.maxAttackMoves=std::clamp(options_.maxAttackMoves,1,12);
    options_.maxWorkUnits=std::clamp(options_.maxWorkUnits,1,1000000);
    options_.timeBudgetMs=std::clamp(options_.timeBudgetMs,1,5000);
    cancel_=cancel;
    aborted_=false;
    deadline_=std::chrono::steady_clock::now()+std::chrono::milliseconds(options_.timeBudgetMs);
    if(attacker==Stone::Empty || source.checkWin()!=Stone::Empty || stopped()) {
        if(aborted_) result_.status=VCFStatus::Aborted;
        return result_;
    }
    Board board=source;
    tactical_detail::WinningPoints points(board);
    Point move;
    int provenAttackMoves=0;
    if(prove(board,points,attacker,options_.maxAttackMoves,Point{},0,move,provenAttackMoves)) {
        if(interrupted()) {
            result_.status=VCFStatus::Aborted;
            return result_;
        }
        result_.status=VCFStatus::Proven;
        result_.move=move;
        result_.attackMoves=provenAttackMoves;
        // 进攻方先手，k 次进攻对应 k 手进攻 + k-1 手防守，共 2k-1 个半回合。
        result_.provenPlies=provenAttackMoves>0 ? 2*provenAttackMoves-1 : 0;
    } else if(aborted_) result_.status=VCFStatus::Aborted;
    return result_;
}
