#pragma once
#include "core/Board.h"
#include "ai/Evaluator/Evaluator.h"
#include "ai/ATK&DEF/MoveGen.h"
#include "Search.h"
#include "ai/ATK&DEF/VCFSearch.h"
#include "ai/ATK&DEF/ThreatSearch.h"

class AIEngine {
public:
    AIEngine();
    SearchResult think(const Board& board,int timeLimitMs=1500,const std::atomic<bool>* cancel=nullptr,
                       SearchOptions options=SearchOptions{});
private:
    Evaluator evaluator_;
    MoveGenerator moveGen_;
    Searcher searcher_;
    VCFSearcher vcfSearcher_;
    ThreatSearch threatSearcher_;
};
