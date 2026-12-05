#pragma once

#include "NeuralPlatform.h"
#include "NeuralTypes.h"

#include <cassert>


struct Pattern2x
{
    Pattern patBlack : 4;
    Pattern patWhite : 4;

    Pattern operator[](Color side) const { return side == BLACK ? patBlack : patWhite; }
};
static_assert(sizeof(Pattern2x) == sizeof(uint8_t));

namespace PatternConfig {

template <Rule R>
constexpr int HalfLineLen = R == Rule::FREESTYLE ? 4 : 5;

template <Rule R>
constexpr int KeyLen = HalfLineLen<R> * 4;

template <Rule R>
constexpr int KeyCnt = 1 << KeyLen<R>;

extern Pattern2x   PATTERN2x[KeyCnt<FREESTYLE>];
extern Pattern2x   PATTERN2xStandard[KeyCnt<STANDARD>];
extern Pattern2x   PATTERN2xRenju[KeyCnt<RENJU>];
extern PatternCode PCODE[PATTERN_NB][PATTERN_NB][PATTERN_NB][PATTERN_NB];
extern uint8_t     DEFENCE[KeyCnt<FREESTYLE>][2];
extern uint8_t     DEFENCEStandard[KeyCnt<STANDARD>][2];
extern uint8_t     DEFENCERenju[KeyCnt<RENJU>][2];


template <Rule R>
inline uint64_t fuseKey(uint64_t key)
{
    static_assert(HalfLineLen<R> == 4 || HalfLineLen<R> == 5, "incorrect half line length");

    if constexpr (HalfLineLen<R> == 4) {
#ifdef USE_BMI2
        key = _pext_u64(key, 0x3fcff);
#else
        key = ((key >> 2) & 0xff00) | (key & 0x00ff);
#endif
    }
    else if constexpr (HalfLineLen<R> == 5) {
#ifdef USE_BMI2
        key = _pext_u64(key, 0x3ff3ff);
#else
        key = ((key >> 2) & 0xffc00) | (key & 0x003ff);
#endif
    }

    return key;
}


template <Rule R>
inline Pattern2x lookupPattern(uint64_t key)
{
    static_assert(R == FREESTYLE || R == STANDARD || R == RENJU,
                  "incorrect rule to lookup pattern");

    key = fuseKey<R>(key);

    if constexpr (R == Rule::FREESTYLE)
        return PATTERN2x[key];
    else if constexpr (R == Rule::STANDARD)
        return PATTERN2xStandard[key];
    else if constexpr (R == Rule::RENJU)
        return PATTERN2xRenju[key];
}


template <Rule R>
inline uint8_t lookupDefenceTable(uint64_t key, Color attackSide)
{
    static_assert(R == FREESTYLE || R == STANDARD || R == RENJU,
                  "incorrect rule to lookup defence table");
    assert(attackSide == BLACK || attackSide == WHITE);

    key = fuseKey<R>(key);














    if constexpr (R == Rule::FREESTYLE)
        return DEFENCE[key][attackSide];
    else if constexpr (R == Rule::STANDARD)
        return DEFENCEStandard[key][attackSide];
    else if constexpr (R == Rule::RENJU)
        return DEFENCERenju[key][attackSide];
}

}
