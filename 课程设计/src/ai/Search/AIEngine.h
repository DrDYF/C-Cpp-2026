#pragma once
#include "core/Board.h"
#include "ai/Evaluator/Evaluator.h"
#include "ai/Tactics/MoveGen.h"
#include "Search.h"
#include "ai/Tactics/VCFSearch.h"
#include "ai/Tactics/ThreatSearch.h"

class AIEngine {
public:
    AIEngine();
    SearchResult think(const Board& board,int timeLimitMs,const std::atomic<bool>* cancel,
                       const SearchOptions& options);
private:
    Evaluator evaluator_;
    MoveGenerator moveGen_;
    Searcher searcher_;
    VCFSearcher vcfSearcher_;
    ThreatSearch threatSearcher_;
};
