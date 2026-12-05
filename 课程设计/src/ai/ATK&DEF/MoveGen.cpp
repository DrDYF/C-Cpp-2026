#include "MoveGen.h"
#include "WinningPoints.h"
#include <algorithm>
#include <cstdlib>

namespace {
constexpr int Side=BoardConst::SIZE, Cells=Side*Side;
int pointId(Point p) { return p.y*Side+p.x; }
Point point(int id) { return {id%Side,id/Side}; }

enum class Threat { Quiet, Three, DoubleThree, Four, FourThree, Fork };

Threat grade(const LandingAnalysis& a) {
    if(a.openFours || a.fours>1) return Threat::Fork;
    if(a.fours) return a.threes ? Threat::FourThree : Threat::Four;
    if(a.threes>1) return Threat::DoubleThree;
    return a.threes ? Threat::Three : Threat::Quiet;
}

struct Bid {
    std::array<Threat,2> grade;
    std::array<int,2> score;
    int distance;
};
}

bool MoveGenerator::forkBlocks(const Board& board,Stone opponent,const std::vector<Point>& threats,MoveMask& blocks) {
    if(threats.empty()) return false;
    tactical_detail::WinningPoints wins(board);
    bool found=false;
    for(Point threat:threats) {
        wins.update(threat,opponent,true);
        auto ends=wins.find(opponent);
        wins.update(threat,opponent,false);
        const auto count=ends.count();
        if(count<2) continue;

        if(count>2) ends.reset();
        ends.set(pointId(threat));
        if(found) blocks&=ends;
        else { blocks=ends; found=true; }
        if(blocks.none()) break;
    }
    return found;
}

bool MoveGenerator::fourThreeBlocks(const Board& board,Stone opponent,const std::vector<Point>& threats,MoveMask& blocks) {
    const int side=opponent==Stone::Black ? 0 : 1;
    bool found=false;
    for(Point threat:threats) {
        MoveMask replies;
        replies.set(pointId(threat));
        const auto& analysis=evaluator_.readGeneratedAnalysis(board,threat)[side];
        const auto& shapes=evaluator_.moveShapes_[pointId(threat)];

        for(int d=0;d<4;++d) {
            const auto shape=shapes[d][side];
            if(shape!=ShapeType::BLOCKED_FOUR && !(shape==ShapeType::THREE && analysis.threes==1)) continue;
            int8_t line[9];
            board.readLandingLine(threat,d,line);
            line[4]=static_cast<int8_t>(opponent);
            const auto& direction=Board::LandingDirections[d];
            for(int i=0;i<9;++i) if(line[i]==0) {
                line[i]=static_cast<int8_t>(side==0 ? Stone::White : Stone::Black);
                if(evaluator_.pattern_.recognizeLine(line,line[4])!=shape)
                    replies.set(pointId({threat.x+(i-4)*direction[0],threat.y+(i-4)*direction[1]}));
                line[i]=0;
            }
        }
        blocks=found ? blocks&replies : replies;
        found=true;
        if(blocks.none()) break;
    }
    return found;
}

MoveGenerator::MoveGenerator(Evaluator& evaluator):evaluator_(evaluator) {}

std::vector<Point> MoveGenerator::generateMoves(const Board& board,Stone color,int maxCount,MoveTierMode mode,
                                               std::array<std::array<int,2>,225>* scores,Point* omittedFourThree,
                                               MoveTailPolicy tailPolicy,MoveMask* priority) {
    if(omittedFourThree) *omittedFourThree=Point{};
    if(priority) priority->reset();
    if(maxCount<=0 || board.checkWin()!=Stone::Empty) return {};
    std::vector<ScoredMove> scored;
    scored.reserve(std::min(225,maxCount)+16);
    const int own=color==Stone::Black?0:1;
    const bool tacticalDefense=mode==MoveTierMode::Structural && tailPolicy==MoveTailPolicy::TacticalDefense;
    const bool defend=tacticalDefense || (mode==MoveTierMode::Structural && tailPolicy==MoveTailPolicy::DefendOpenFour);
    bool immediate=false;
    std::vector<Point> openFourThreats;
    std::vector<Point> fourThreeThreats;
    const auto scoreMove=[&](Point p,const MoveAnalysis& analysis) {
        if(scores) (*scores)[p.y*15+p.x]={analysis[0].score,analysis[1].score};
        const int attack=analysis[own].score, defense=analysis[1-own].score;
        int tier;
        bool retainFork=false;
        if(mode==MoveTierMode::LegacyScore) {
            tier=attack>=ShapeScore::FIVE ? 0 : defense>=ShapeScore::FIVE ? 1 :
                 defense>=ShapeScore::BLOCKED_FOUR ? 2 : attack>=ShapeScore::BLOCKED_FOUR ? 3 : 4;
        } else {
            tier=analysis[own].five ? 0 : analysis[1-own].five ? 1 :
                 analysis[1-own].fours>0 ? 2 : analysis[own].fours>0 ? 3 : 4;

            retainFork=analysis[own].openFours>0 || analysis[own].fours>1;
            if(defend) {
                immediate|=tier<=1;
                const auto& enemy=analysis[1-own];
                if(enemy.openFours>0 || (tacticalDefense && enemy.fours>1)) openFourThreats.push_back(p);
                else if(tacticalDefense && enemy.fours==1 && enemy.threes>0) fourThreeThreats.push_back(p);
            }
        }
        int score=attack+defense*11/10;
        score=score*4+28-(std::abs(p.x-7)+std::abs(p.y-7));
        scored.push_back({p,score,tier,retainFork});
    };
    evaluator_.forEachCandidateAnalysis(board,scoreMove);
    const auto less=[](const ScoredMove& a,const ScoredMove& b) {
        if(a<b) return true;
        if(b<a) return false;
        return a.move.y*15+a.move.x<b.move.y*15+b.move.x;
    };
    const auto k=std::min<std::size_t>(maxCount,scored.size());
    std::partial_sort(scored.begin(),scored.begin()+k,scored.end(),less);
    MoveMask defenseStage;
    const Stone opponent=color==Stone::Black ? Stone::White : Stone::Black;
    if(defend && !immediate && (forkBlocks(board,opponent,openFourThreats,defenseStage) ||
                                 (tacticalDefense && fourThreeBlocks(board,opponent,fourThreeThreats,defenseStage)))) {

        for(const auto& candidate:scored) {
            const auto& attack=evaluator_.readGeneratedAnalysis(board,candidate.move)[own];
            if(attack.fours>0) defenseStage.set(pointId(candidate.move));
        }
        if(tacticalDefense) {

            for(int id=0;id<BoardConst::SIZE*BoardConst::SIZE;++id) if(defenseStage.test(id)) {
                const Point p{id%BoardConst::SIZE,id/BoardConst::SIZE};
                if(!board.isCandidate(p)) scoreMove(p,evaluator_.analyzeMove(board,p));
            }
        }
        if(priority) *priority=defenseStage;
    }
    auto middle=scored.begin()+k;
    const bool staged=defenseStage.any();
    // 候选限宽不能丢掉必防点和优先强制着。
    const int retainedTier=mode==MoveTierMode::Structural && tailPolicy==MoveTailPolicy::KeepForcingFours ? 3 : 2;
    auto end=std::partition(middle,scored.end(),[&](const ScoredMove& m) {
        return m.tier<=retainedTier || m.retainFork || (staged && defenseStage.test(pointId(m.move)));
    });
    std::sort(middle,end,less);
    if(omittedFourThree && mode==MoveTierMode::Structural) {

        auto best=scored.end();
        for(auto it=end;it!=scored.end();++it) {
            if(it->tier!=3 || (best!=scored.end() && !less(*it,*best))) continue;
            const auto& attack=evaluator_.readGeneratedAnalysis(board,it->move)[own];
            if(attack.threes>0) best=it;
        }
        if(best!=scored.end()) *omittedFourThree=best->move;
    }
    std::vector<Point> result;
    result.reserve(end-scored.begin());
    if(staged) {
        for(auto it=scored.begin();it!=end;++it)
            if(defenseStage.test(pointId(it->move))) result.push_back(it->move);
    }
    for(auto it=scored.begin();it!=end;++it)
        if(!staged || !defenseStage.test(pointId(it->move))) result.push_back(it->move);
    return result;
}

InitiativeSelection MoveGenerator::pickInitiativeMoves(const Board& board,Stone color,int width) {
    InitiativeSelection result;
    if(width<=0 || color==Stone::Empty || board.checkWin()!=Stone::Empty) return result;
    const int own=color==Stone::Black ? 0 : 1, other=1-own;
    std::array<Bid,Cells> bids;
    std::array<std::uint8_t,Cells> ids;
    int count=0;
    MoveMask wins[2], counters;
    std::vector<Point> possibleForks;
    evaluator_.forEachCandidateAnalysis(board,[&](Point p,const MoveAnalysis& a) {
        const int id=pointId(p);
        ids[count++]=static_cast<std::uint8_t>(id);
        auto& b=bids[id];
        b={{grade(a[0]),grade(a[1])},{a[0].score,a[1].score},
           std::abs(p.x-Side/2)+std::abs(p.y-Side/2)};
        if(a[own].five) wins[own].set(id);
        if(a[other].five) wins[other].set(id);
        if(a[own].fours) counters.set(id);
        if(b.grade[other]==Threat::Fork) possibleForks.push_back(p);
    });
    if(!count) return result;
    if(wins[own].any() || wins[other].any()) {
        const bool canWin=wins[own].any();
        result.phase=canWin ? InitiativePhase::WinNow : InitiativePhase::BlockFive;
        const auto& required=wins[canWin ? own : other];
        for(int i=0;i<count;++i) if(required.test(ids[i])) result.moves.push_back(point(ids[i]));
        return result;
    }

    const auto better=[&](int a,int b,int side) {
        const auto& x=bids[a];
        const auto& y=bids[b];
        if(x.grade[side]!=y.grade[side]) return x.grade[side]>y.grade[side];
        if(x.score[side]!=y.score[side]) return x.score[side]>y.score[side];
        if(x.score[1-side]!=y.score[1-side]) return x.score[1-side]>y.score[1-side];
        if(x.distance!=y.distance) return x.distance<y.distance;
        return a<b;
    };
    MoveMask direct;
    if(forkBlocks(board,own==0 ? Stone::White : Stone::Black,possibleForks,direct)) {
        // 反冲四可以争回先手，和直接防守一起保留。
        const auto eligible=direct|counters;
        if(eligible.any()) {
            auto end=std::partition(ids.begin(),ids.begin()+count,[&](int id) { return eligible.test(id); });
            const auto group=[&](int id) {
                return bids[id].grade[own]==Threat::Fork ? 0 : direct.test(id) ? 1 : 2;
            };
            std::sort(ids.begin(),end,[&](int a,int b) {
                return group(a)!=group(b) ? group(a)<group(b) : better(a,b,own);
            });
            result.phase=InitiativePhase::AnswerFork;
            for(auto it=ids.begin();it!=end;++it) result.moves.push_back(point(*it));
            return result;
        }
    }

    const int k=std::min(width,count);
    std::array<std::uint8_t,Cells> opponents;
    std::copy_n(ids.begin(),count,opponents.begin());
    for(int side:{own,other}) {
        auto& lane=side==own ? ids : opponents;
        std::partial_sort(lane.begin(),lane.begin()+k,lane.begin()+count,
                          [&](int a,int b) { return better(a,b,side); });
    }

    int turn=bids[opponents[0]].grade[other]>bids[ids[0]].grade[own] ? other : own;
    int cursor[2]={};
    MoveMask picked;
    result.moves.reserve(k);
    while(static_cast<int>(result.moves.size())<k) {
        const auto& lane=turn==own ? ids : opponents;
        auto& i=cursor[turn];
        while(picked.test(lane[i])) ++i;
        const int id=lane[i++];
        picked.set(id);
        result.moves.push_back(point(id));
        turn=1-turn;
    }
    return result;
}
