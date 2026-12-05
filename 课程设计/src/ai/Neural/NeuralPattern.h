#pragma once

#include "NeuralPlatform.h"
#include "NeuralTypes.h"



struct Pattern2x
{
    Pattern patBlack : 4;
    Pattern patWhite : 4;

    Pattern operator[](Color side) const { return side == BLACK ? patBlack : patWhite; }
};
static_assert(sizeof(Pattern2x) == sizeof(uint8_t));

namespace PatternConfig {

template <Rule R>
constexpr int HalfLineLen = 4;

template <Rule R>
constexpr int KeyLen = HalfLineLen<R> * 4;

template <Rule R>
constexpr int KeyCnt = 1 << KeyLen<R>;

extern Pattern2x   PATTERN2x[KeyCnt<FREESTYLE>];
extern PatternCode PCODE[PATTERN_NB][PATTERN_NB][PATTERN_NB][PATTERN_NB];


template <Rule R>
inline uint64_t fuseKey(uint64_t key)
{
    static_assert(HalfLineLen<R> == 4, "incorrect half line length");
#ifdef USE_BMI2
    key = _pext_u64(key, 0x3fcff);
#else
    key = ((key >> 2) & 0xff00) | (key & 0x00ff);
#endif

    return key;
}


template <Rule R>
inline Pattern2x lookupPattern(uint64_t key)
{
    static_assert(R == Rule::FREESTYLE, "only freestyle is supported");
    return PATTERN2x[fuseKey<R>(key)];
}

}
