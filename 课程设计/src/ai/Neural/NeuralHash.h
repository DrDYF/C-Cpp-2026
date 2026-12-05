#pragma once

#include "NeuralPos.h"
#include "NeuralTypes.h"

#include <cstdint>

namespace Hash {


constexpr uint64_t LCHash(uint64_t x)
{
    return x * 6364136223846793005ULL + 1442695040888963407ULL;
}

extern HashKey zobrist[SIDE_NB][FULL_BOARD_CELL_COUNT];
extern HashKey zobristSide[SIDE_NB];

}
