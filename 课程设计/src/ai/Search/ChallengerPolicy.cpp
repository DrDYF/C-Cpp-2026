#include "ChallengerPolicy.h"
#include <algorithm>

namespace challenger {
namespace {
constexpr int LMR_MIN_DEPTH = 3;
constexpr int LMR_MORE_MOVES = 6;
constexpr int LMR_DEEP = 6;
constexpr double TIME_SOFT_MUL = 1.5;
constexpr double TIME_SOFT_MIN_USED = 0.5;

bool stopBeforeNext(long long previous,long long nodes,long long lastUs,long long usedUs,long long leftUs) {
    if(leftUs<=0) return true;
    if(lastUs<=0 || usedUs<=0) return false;
    const double ebf=previous>0 ? double(nodes)/double(previous) : 3.0;
    const double predicted=lastUs*std::clamp(ebf,1.5,8.0);
    return usedUs >= (double(usedUs)+leftUs)*TIME_SOFT_MIN_USED &&
           predicted > leftUs*TIME_SOFT_MUL;
}

int reduction(int normalDepth,int index) {
    if(normalDepth<LMR_MIN_DEPTH || index<4) return 0;
    const int r=1+(index>=LMR_MORE_MOVES)+(normalDepth>=LMR_DEEP);
    return std::min({r,2,normalDepth-1});
}
}

SearchOptions productionOptions() {
    SearchOptions options;
    options.maxDepth=24;
    options.stopBeforeNext=stopBeforeNext;
    options.reduceQuiet=reduction;
    options.proveAttack=true;
    options.filterDefense=true;
    options.tacticalDefense=true;
    return options;
}
}
