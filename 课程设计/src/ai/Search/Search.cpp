#include "Search.h"
#include <algorithm>
#include <cstdlib>
#include <utility>

namespace {
constexpr int INF=SearchScore::Infinity;

void sortQuiescentMoves(std::vector<ScoredMove>& forcing,const std::array<std::array<int,2>,225>& scores,int own) {
    auto oldTier=[&](Point p) {
        const auto& pair=scores[p.y*15+p.x];
        return pair[own]>=ShapeScore::FIVE ? 0 : pair[1-own]>=ShapeScore::FIVE ? 1 :
               pair[1-own]>=ShapeScore::BLOCKED_FOUR ? 2 : pair[own]>=ShapeScore::BLOCKED_FOUR ? 3 : 4;
    };
    auto distance=[](Point p) { return std::abs(p.x-7)+std::abs(p.y-7); };

    std::stable_sort(forcing.begin(),forcing.end(),[&](const ScoredMove& a,const ScoredMove& b) {
        if(a.score!=b.score) return a.score>b.score;
        const int ta=oldTier(a.move), tb=oldTier(b.move);
        if(ta!=tb) return ta<tb;
        return distance(a.move)<distance(b.move);
    });
}
}

Searcher::Searcher(Evaluator& e,MoveGenerator& m):evaluator_(e),moveGen_(m),tt_(64) {}
bool Searcher::expired() {
#ifdef GOMOKU_UI_ROOT_PROGRESS
    if(cancel_ && cancel_->load()) timeUp_=true;
    else {
        const auto now=std::chrono::steady_clock::now();
        if(now>=deadline_) timeUp_=true;

        if(!timeUp_ && options_.rootProgress && now>=nextRootReport_ && activeRoot_.isValid() &&
           (activeRoot_!=reportedRoot_ || completedDepth_!=reportedDepth_)) {
            reportedRoot_=activeRoot_;
            reportedDepth_=completedDepth_;
            nextRootReport_=now+std::chrono::milliseconds(50);
            (*options_.rootProgress)(reportedRoot_,reportedDepth_);
        }
    }
#else
    if((cancel_ && cancel_->load()) || std::chrono::steady_clock::now()>=deadline_) timeUp_=true;
#endif
    return timeUp_;
}
void Searcher::orderMoves(const Board& board,std::vector<Point>& moves,Stone color,int ply,Point ttMove,
                          bool generated,const MoveMask* priority,InitiativePhase phase) {

    if(!options_.heuristics || moves.size()<2 || phase==InitiativePhase::AnswerFork) return;
    std::array<int,225> tiers{};
    std::array<int,225> scores{};
    const int own=color==Stone::Black?0:1;
    for(Point p:moves) {
        const auto& analysis=generated ? evaluator_.readGeneratedAnalysis(board,p) : evaluator_.analyzeMove(board,p);
        const int attack=analysis[own].score, defense=analysis[1-own].score;
        int tier=analysis[own].five ? 0 : analysis[1-own].five ? 1 :
                 analysis[1-own].fours>0 ? 2 : analysis[own].fours>0 ? 3 : 6;


        if(tier==6 && p==ttMove) tier=4;
        else if(tier==6 && ply<64 && (p==killers_[ply][0] || p==killers_[ply][1])) tier=5;
        const int id=p.y*15+p.x;
        tiers[id]=tier;
        scores[id]=attack+defense*11/10;
    }
    std::stable_sort(moves.begin(),moves.end(),[&](Point a,Point b) {
        const int ia=a.y*15+a.x, ib=b.y*15+b.x;
        if(priority && priority->test(ia)!=priority->test(ib)) return priority->test(ia);
        if(tiers[ia]!=tiers[ib]) return tiers[ia]<tiers[ib];
        if(tiers[ia]<=3 && scores[ia]!=scores[ib]) return scores[ia]>scores[ib];
        if(tiers[ia]==6) {
            const int ha=history_[own][ia], hb=history_[own][ib];
            if(ha!=hb) return ha>hb;
        }
        return false;
    });
}
void Searcher::recordCutoff(Point move,Stone color,int depth,int ply) {
    if(!options_.heuristics) return;
    if(ply<64 && killers_[ply][0]!=move) { killers_[ply][1]=killers_[ply][0]; killers_[ply][0]=move; }
    int& value=history_[color==Stone::Black?0:1][move.y*15+move.x];
    value=std::min(1000000,value+depth*depth);
}
int Searcher::childScore(Board& board,Stone color,int depth,int alpha,int beta,int ply,bool first,bool extended) {
    if(first || !options_.pvs) return -negamax(board,color,depth,-beta,-alpha,ply,extended);
    int score=-negamax(board,color,depth,-alpha-1,-alpha,ply,extended);
    if(!timeUp_ && score>alpha && score<beta) {
        score=-negamax(board,color,depth,-beta,-alpha,ply,extended);
    }
    return score;
}
SearchResult Searcher::search(const Board& board,Stone color,int timeLimitMs,const std::atomic<bool>* cancel,
                              SearchOptions options,const RootSearchPlan* plan) {
    cancel_=cancel; nodes_=0; timeUp_=false; options_=options;
#ifdef GOMOKU_UI_ROOT_PROGRESS
    activeRoot_=reportedRoot_=Point{};
    completedDepth_=reportedDepth_=0;
    nextRootReport_=std::chrono::steady_clock::time_point::min();
#endif
    options_.quiescenceDepth=std::clamp(options_.quiescenceDepth,0,8);
    const int leafMode=options_.quiescence ? options_.quiescenceDepth+(options_.threatEvasion?16:0) : -1;
    const int reductionLimit=options_.reduceQuiet ? std::clamp(options_.reductionLimit,0,2) : 0;
    bool leafChanged=false;
#ifdef GOMOKU_NEURAL_VALUE
    const auto* neuralValue=options_.neuralValue;
    const int neuralScale=neuralValue ? options_.neuralValueScale : 1;
    const int neuralMargin=neuralValue ? options_.neuralValueMargin : 0;
    leafChanged=neuralValue!=ttNeuralValue_ || neuralScale!=ttNeuralScale_ || neuralMargin!=ttNeuralMargin_;
    ttNeuralValue_=neuralValue; ttNeuralScale_=neuralScale; ttNeuralMargin_=neuralMargin;
#endif
    if(leafChanged || leafMode!=ttQuiescenceDepth_ || ttReduction_!=options_.reduceQuiet ||
       ttReductionLimit_!=reductionLimit) {
        tt_.clear();
        ttQuiescenceDepth_=leafMode;
        ttReduction_=options_.reduceQuiet;
        ttReductionLimit_=reductionLimit;
    }
    killers_={}; history_={};
    deadline_=plan ? plan->deadline : std::chrono::steady_clock::now()+std::chrono::milliseconds(std::max(1,timeLimitMs));
    SearchResult result;
    if(board.checkWin()!=Stone::Empty || board.getHistory().size()==225) { result.status=SearchStatus::Terminal; return result; }
    if(cancel_ && cancel_->load()) { result.status=SearchStatus::Cancelled; return result; }
    const auto tailPolicy=options_.tacticalDefense ? MoveTailPolicy::TacticalDefense :
        options_.defendOpenFour ? MoveTailPolicy::DefendOpenFour : MoveTailPolicy::Standard;
    auto candidates=options_.initiativePicker ? moveGen_.pickInitiativeMoves(board,color,options_.rootCandidates).moves :
        moveGen_.generateMoves(board,color,options_.rootCandidates,MoveTierMode::Structural,
                               nullptr,nullptr,tailPolicy);
    if(plan && plan->allowed.any()) {

        auto remaining=plan->allowed;
        candidates.erase(std::remove_if(candidates.begin(),candidates.end(),[&](Point p) {
            const int id=p.y*15+p.x;
            if(!remaining.test(id)) return true;
            remaining.reset(id);
            return false;
        }),candidates.end());
        for(int i=0;i<225;++i) if(remaining.test(i) && board.at({i%15,i/15})==Stone::Empty)
            candidates.emplace_back(i%15,i/15);
    }
    if(candidates.empty()) {
        for(int y=0;y<15 && candidates.empty();++y) for(int x=0;x<15;++x)
            if(board.at(Point(x,y))==Stone::Empty) { candidates.push_back(Point(x,y)); break; }
        result.reason=SearchReason::Fallback;
    }
    if(candidates.empty()) { result.status=SearchStatus::NoLegalMove; return result; }
    result.move=candidates.front(); result.status=SearchStatus::Move;
    evaluator_.beginPosition(board);
    using Clock=std::chrono::steady_clock;
    const auto micros=[](Clock::duration d){return std::chrono::duration_cast<std::chrono::microseconds>(d).count();};
    const auto mainStart=Clock::now();

    long long previousLayerNodes=0,lastLayerNodes=0,lastLayerMicros=0;
    for(int depth=1;depth<=std::clamp(options_.maxDepth,1,60) && !expired();++depth) {
        const auto layerStart=options_.stopBeforeNext ? Clock::now() : mainStart;
        const auto priorNodes=nodes_;
        if(options_.stopBeforeNext && result.depth>0 &&
           options_.stopBeforeNext(previousLayerNodes,lastLayerNodes,lastLayerMicros,
                                   micros(layerStart-mainStart),micros(deadline_-layerStart))) break;
        if(options_.rootOrdering) {
            auto previous=std::find(candidates.begin(),candidates.end(),result.move);
            if(previous!=candidates.end()) std::rotate(candidates.begin(),previous,previous+1);
        }
        Board position=board;
        int alpha=-INF,beta=INF,score=-INF;
        Point best=candidates.front(); bool first=true;
        for(Point move:candidates) {
            if(expired()) break;
            if(!position.place(move,color)) continue;
            evaluator_.makeMove(position,move);
            Stone opponent=color==Stone::Black?Stone::White:Stone::Black;
#ifdef GOMOKU_UI_ROOT_PROGRESS
            activeRoot_=move;
#endif
            int value=childScore(position,opponent,depth-1,alpha,beta,1,first);
#ifdef GOMOKU_UI_ROOT_PROGRESS
            activeRoot_=Point{};
#endif
            position.undo(); evaluator_.unmakeMove();
            if(timeUp_) break;
            first=false;
            if(value>score) { score=value; best=move; }
            alpha=std::max(alpha,value);
        }

        // 这一层没搜完就沿用上一层的结果。
        if(expired()) break;
        result.move=best; result.score=score; result.depth=depth;
#ifdef GOMOKU_UI_ROOT_PROGRESS
        completedDepth_=depth;
#endif
        if(options_.stopBeforeNext) {
            previousLayerNodes=lastLayerNodes;
            lastLayerNodes=nodes_-priorNodes;
            lastLayerMicros=micros(Clock::now()-layerStart);
        }




        if(score>=SearchScore::Mate-3) break;
    }
    result.nodes=nodes_;
    if(cancel_ && cancel_->load()) { result.move=Point{}; result.status=SearchStatus::Cancelled; }
#ifdef GOMOKU_UI_ROOT_PROGRESS
    if(options_.rootProgress) (*options_.rootProgress)(Point{},completedDepth_);
#endif
    return result;
}
int Searcher::leafScore(Board& board,Stone color,int alpha,int beta) {
    constexpr int Bound=SearchScore::Mate/2;
    const int classic=std::clamp(evaluator_.evaluate(board,color),-Bound,Bound);
#ifdef GOMOKU_NEURAL_VALUE
    if(const auto* model=options_.neuralValue) {
        // 网络分只能在经典分附近修正，不替代战术判断。
        const int lo=std::max(-Bound,classic-options_.neuralValueMargin);
        const int hi=std::min(Bound,classic+options_.neuralValueMargin);

        if(hi<alpha) return hi;
        if(lo>beta) return lo;
        return std::clamp(model->score(board)*options_.neuralValueScale,lo,hi);
    }
#else
    (void)alpha; (void)beta;
#endif
    return classic;
}
int Searcher::quiesce(Board& board,Stone color,int alpha,int beta,int ply,int remaining) {
    ++nodes_;
    if(expired()) return 0;

    const Stone winner=board.checkWin();
    if(winner!=Stone::Empty)
        return winner==color ? SearchScore::Mate-ply : -SearchScore::Mate+ply;
    if(board.getHistory().size()==225) return 0;

    const Stone opponent=color==Stone::Black ? Stone::White : Stone::Black;
    const int ownIndex=color==Stone::Black ? 0 : 1;
    std::array<std::array<int,2>,225> candidateScores;
    const auto candidates=evaluator_.collectCandidateScores(board,candidateScores);
    if(expired()) return 0;
    if(candidates.empty())
        return leafScore(board,color,alpha,beta);

    std::vector<Point> ownWins;
    std::vector<Point> opponentWins;
    std::vector<ScoredMove> forcing;
    ownWins.reserve(4); opponentWins.reserve(4); forcing.reserve(12);
    for(Point move:candidates) {
        const auto& scores=candidateScores[move.y*15+move.x];
        const int attack=scores[ownIndex];
        const int defense=scores[1-ownIndex];
        if(attack>=ShapeScore::FIVE) ownWins.push_back(move);
        if(defense>=ShapeScore::FIVE) opponentWins.push_back(move);
        else if(attack>=ShapeScore::BLOCKED_FOUR || defense>=ShapeScore::BLOCKED_FOUR)
            forcing.push_back({move,attack+defense*11/10});
    }
    if(!ownWins.empty()) return SearchScore::Mate-(ply+1);
    if(opponentWins.size()>1) return -SearchScore::Mate+(ply+2);




    if(opponentWins.size()==1) {
        const Point block=opponentWins.front();
        if(expired() || !board.place(block,color)) return 0;
        evaluator_.makeMove(board,block);
        int value;

        if(options_.tacticalDefense && ply<63) {
            value=-quiesce(board,opponent,-beta,-alpha,ply+1,remaining);
        } else if(remaining>0 && ply<63) value=-quiesce(board,opponent,-beta,-alpha,ply+1,remaining-1);
        else value=-leafScore(board,opponent,-beta,-alpha);
        board.undo(); evaluator_.unmakeMove();
        return value;
    }

    bool mustEvade=false;
    if(options_.threatEvasion) for(Point move:candidates) {
        if(evaluator_.moveThreats(board,move)[1-ownIndex].decisiveThreat()) mustEvade=true;
    }
    const int standPat=leafScore(board,color,alpha,beta);
    if(remaining<=0 || ply>=63) return standPat;
    // 必须应战时，不能用不落子的估分截断搜索。
    if(!mustEvade) {
        if(forcing.empty() || standPat>=beta) return standPat;
        if(standPat>alpha) alpha=standPat;
    }
    sortQuiescentMoves(forcing,candidateScores,ownIndex);

    int best=mustEvade ? -INF : standPat;
    for(const ScoredMove& candidate:forcing) {
        if(expired()) return 0;
        const Point move=candidate.move;
        if(!board.place(move,color)) continue;
        evaluator_.makeMove(board,move);
        int score;
        const Stone next=opponent;
        if(board.checkWin()==color) score=SearchScore::Mate-(ply+1);
        else score=-quiesce(board,next,-beta,-alpha,ply+1,remaining-1);
        board.undo(); evaluator_.unmakeMove();
        if(timeUp_) return 0;
        if(score>best) best=score;
        if(score>alpha) alpha=score;
        if(alpha>=beta) break;
    }
    return best;
}

int Searcher::negamax(Board& board,Stone color,int depth,int alpha,int beta,int ply,bool extended) {
    if(expired()) return 0;
    Stone winner=board.checkWin();
    if(winner!=Stone::Empty) { ++nodes_; return winner==color ? SearchScore::Mate-ply : -SearchScore::Mate+ply; }
    if(board.getHistory().size()==225) { ++nodes_; return 0; }
    if(depth<=0) {
        if(options_.quiescence) return quiesce(board,color,alpha,beta,ply,options_.quiescenceDepth);
        ++nodes_;
        return leafScore(board,color,alpha,beta);
    }
    ++nodes_;
    const bool staged=!options_.initiativePicker && (options_.defendOpenFour || options_.tacticalDefense);
    const bool retainAll=!options_.initiativePicker && options_.retainForcingFours && !staged;
    const bool retainReply=!options_.initiativePicker && !retainAll && options_.retainFourThreeReply && ply==1;
    uint64_t hash=board.getHash()^(color==Stone::White ? 0x9e3779b97f4a7c15ULL : 0ULL);

    if(retainReply) hash^=0xd1b54a32d192ed03ULL;
    if(retainAll) hash^=0x94d049bb133111ebULL;
    if(staged) hash^=0xbf58476d1ce4e5b9ULL;
    if(options_.initiativePicker) hash^=0x243f6a8885a308d3ULL;

    if(options_.tacticalDefense) hash^=extended ? 0xa0761d6478bd642fULL : 0xe7037ed1a0b428dbULL;
    int ttScore; Point ttMove; TTEntry::Flag ttFlag;
    const int originalAlpha=alpha;
    if(tt_.probe(hash,depth,ttScore,ttMove,ttFlag,ply)) {
        if(ttFlag==TTEntry::EXACT) return ttScore;
        if(ttFlag==TTEntry::ALPHA && ttScore<=alpha) return ttScore;
        if(ttFlag==TTEntry::BETA && ttScore>=beta) return ttScore;
    }
    Point omittedFourThree;
    MoveMask priority;
    const auto tailPolicy=options_.tacticalDefense ? MoveTailPolicy::TacticalDefense :
                          staged ? MoveTailPolicy::DefendOpenFour :
                          retainAll ? MoveTailPolicy::KeepForcingFours : MoveTailPolicy::Standard;
    InitiativePhase phase=InitiativePhase::Ordinary;
    std::vector<Point> moves;
    if(options_.initiativePicker) {
        auto selected=moveGen_.pickInitiativeMoves(board,color,12);
        phase=selected.phase;
        moves=std::move(selected.moves);
    } else {
        moves=moveGen_.generateMoves(board,color,12,MoveTierMode::Structural,nullptr,
                                    retainReply ? &omittedFourThree : nullptr,tailPolicy,staged ? &priority : nullptr);
    }
    if(expired()) return 0;
    if(moves.empty()) return 0;
    const int own=color==Stone::Black?0:1;
    const bool generated=&moveGen_.evaluator_==&evaluator_;
    std::vector<Point> blocks;
    MoveMask quiet;
    bool allowReduction=options_.reduceQuiet && options_.pvs && ply>=2 && depth>=4 &&
                        beta==alpha+1 && phase==InitiativePhase::Ordinary && priority.none();
    for(Point move:moves) {
        const auto& scores=generated ? evaluator_.readGeneratedAnalysis(board,move) : evaluator_.analyzeMove(board,move);
        if(scores[own].score>=ShapeScore::FIVE) return SearchScore::Mate-(ply+1);
        if(scores[1-own].score>=ShapeScore::FIVE) blocks.push_back(move);
        if(allowReduction) {
            const auto& enemy=scores[1-own];
            if(enemy.openFours || enemy.fours>1 || (enemy.fours && enemy.threes)) allowReduction=false;
            else if(!enemy.fours && !enemy.threes && !scores[own].fours && !scores[own].threes)
                quiet.set(move.y*15+move.x);
        }
        if(options_.initiativePicker && (scores[own].openFours || scores[own].fours>1))
            priority.set(move.y*BoardConst::SIZE+move.x);
    }
    if(blocks.size()>1) return -SearchScore::Mate+(ply+2);
    if(blocks.size()==1) {
        moves=blocks;
    } else if(omittedFourThree.isValid()) {
        moves.push_back(omittedFourThree);
    }
    const bool extend=options_.tacticalDefense && !extended && blocks.size()==1 && ply<63;
    const int childDepth=depth-1+static_cast<int>(extend);
    tt_.probe(hash,0,ttScore,ttMove,ttFlag,ply);
    orderMoves(board,moves,color,ply,ttMove,generated,priority.any() ? &priority : nullptr,phase);
    int bestScore=-INF; Point bestMove=moves.front(); bool first=true;
    int ordinal=-1;
    for(Point move:moves) {
        ++ordinal;
        if(expired()) return 0;
        if(!board.place(move,color)) continue;
        evaluator_.makeMove(board,move);
        Stone opponent=color==Stone::Black?Stone::White:Stone::Black;
        const bool eligible=allowReduction && !first && blocks.empty() && move!=ttMove &&
            quiet.test(move.y*15+move.x) && (ply>=64 || (move!=killers_[ply][0] && move!=killers_[ply][1]));
        const int reduction=eligible ? std::clamp(options_.reduceQuiet(depth-1,ordinal),0,
                                                  std::min(ttReductionLimit_,depth-2)) : 0;
        int score;
        if(reduction) {
            score=-negamax(board,opponent,childDepth-reduction,-alpha-1,-alpha,ply+1,extended);
            // 减深若发现更好棋或杀棋，恢复深度复核。
            if(!timeUp_ && (score>alpha || std::abs(score)>=SearchScore::MateThreshold)) {
                score=childScore(board,opponent,childDepth,alpha,beta,ply+1,false,extended);
            }
        } else score=childScore(board,opponent,childDepth,alpha,beta,ply+1,first,extended || extend);
        board.undo(); evaluator_.unmakeMove();
        if(timeUp_) return 0;
        first=false;
        if(score>bestScore) { bestScore=score; bestMove=move; }
        alpha=std::max(alpha,score);
        if(alpha>=beta) { recordCutoff(move,color,depth,ply); break; }
    }
    TTEntry::Flag flag=bestScore<=originalAlpha ? TTEntry::ALPHA : bestScore>=beta ? TTEntry::BETA : TTEntry::EXACT;
    tt_.store(hash,depth,bestScore,bestMove,flag,ply);
    return bestScore;
}
