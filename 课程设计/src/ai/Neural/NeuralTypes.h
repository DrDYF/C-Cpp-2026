#pragma once

#include <climits>
#include <cstdint>

typedef uint16_t PatternCode;
typedef int16_t  Score;
typedef int16_t  Eval;
typedef float    Depth;
typedef uint64_t HashKey;

enum Bound {
    BOUND_NONE,
    BOUND_UPPER,
    BOUND_LOWER,
    BOUND_EXACT = BOUND_UPPER | BOUND_LOWER,
};

constexpr Depth DEPTH_QVCF_FULL   = -1.0f;
constexpr Depth DEPTH_QVCF        = -2.0f;
constexpr Depth DEPTH_NONE        = -3.0f;
constexpr Depth DEPTH_LOWER_BOUND = -20.0f;
constexpr Depth DEPTH_UPPER_BOUND = DEPTH_LOWER_BOUND + 255;

enum Color : uint8_t {
    BLACK,
    WHITE,
    WALL,
    EMPTY,
    COLOR_NB,
    SIDE_NB = 2,
};


constexpr Color operator~(Color p)
{
    return Color(p ^ 1);
}




enum Pattern : uint8_t {
    DEAD,
    OL,
    B1,
    F1,
    B2,
    F2,
    F2A,
    F2B,
    B3,
    F3,
    F3S,
    B4,
    F4,
    F5,
    PATTERN_NB
};


enum Pattern4 : uint8_t {
    NONE,
    FORBID,
    L_FLEX2,
    K_BLOCK3,
    J_FLEX2_2X,
    I_BLOCK3_PLUS,
    H_FLEX3,
    G_FLEX3_PLUS,
    F_FLEX3_2X,
    E_BLOCK4,
    D_BLOCK4_PLUS,
    C_BLOCK4_FLEX3,
    B_FLEX4,
    A_FIVE,
    PATTERN4_NB
};




enum Value {
    VALUE_ZERO     = 0,
    VALUE_DRAW     = 0,
    VALUE_MATE     = 30000,
    VALUE_INFINITE = 30001,
    VALUE_NONE     = -30002,
    VALUE_BLOCKED  = -30003,

    VALUE_MATE_IN_MAX_PLY     = VALUE_MATE - 500,
    VALUE_MATED_IN_MAX_PLY    = -VALUE_MATE + 500,
    VALUE_MATE_FROM_DATABASE  = VALUE_MATE_IN_MAX_PLY,
    VALUE_MATED_FROM_DATABASE = VALUE_MATED_IN_MAX_PLY,

    VALUE_EVAL_MAX = 6000,
    VALUE_EVAL_MIN = -6000,
};

constexpr Value operator+(Value d1, Value d2)
{
    return Value(int(d1) + int(d2));
}
constexpr Value operator-(Value d1, Value d2)
{
    return Value(int(d1) - int(d2));
}
constexpr Value operator-(Value d)
{
    return Value(-int(d));
}
inline Value &operator+=(Value &d1, Value d2)
{
    return d1 = d1 + d2;
}
inline Value &operator-=(Value &d1, Value d2)
{
    return d1 = d1 - d2;
}
constexpr Value operator*(int i, Value d)
{
    return Value(i * int(d));
}
constexpr Value operator*(Value d, int i)
{
    return Value(int(d) * i);
}
constexpr Value operator/(Value d, int i)
{
    return Value(int(d) / i);
}
constexpr int operator/(Value d1, Value d2)
{
    return int(d1) / int(d2);
}
inline Value &operator*=(Value &d, int i)
{
    return d = Value(int(d) * i);
}
inline Value &operator/=(Value &d, int i)
{
    return d = Value(int(d) / i);
}
constexpr Value operator+(Value v, int i)
{
    return Value(int(v) + i);
}
constexpr Value operator-(Value v, int i)
{
    return Value(int(v) - i);
}
inline Value &operator+=(Value &v, int i)
{
    return v = v + i;
}
inline Value &operator-=(Value &v, int i)
{
    return v = v - i;
}


constexpr Value mate_in(int ply)
{
    return Value(int(VALUE_MATE) - ply);
}


constexpr Value mated_in(int ply)
{
    return Value(int(-VALUE_MATE) + ply);
}


constexpr int mate_step(Value v, int ply)
{
    return VALUE_MATE - ply - (v < 0 ? -v : v);
}

constexpr int searchValueToStoredValue(Value value, int searchPly)
{
    return value == VALUE_NONE               ? VALUE_NONE
           : value >= VALUE_MATE_IN_MAX_PLY  ? value + searchPly
           : value <= VALUE_MATED_IN_MAX_PLY ? value - searchPly
                                             : value;
}

constexpr Value storedValueToSearchValue(int storedValue, int searchPly)
{
    return storedValue == VALUE_NONE               ? VALUE_NONE
           : storedValue >= VALUE_MATE_IN_MAX_PLY  ? Value(storedValue - searchPly)
           : storedValue <= VALUE_MATED_IN_MAX_PLY ? Value(storedValue + searchPly)
                                                   : Value(storedValue);
}




enum Rule : uint8_t { FREESTYLE, STANDARD, RENJU, RULE_NB };


struct GameRule
{
    Rule rule;
    enum OpeningRule : uint8_t { FREEOPEN, SWAP1, SWAP2 } opRule;

    operator Rule() const { return rule; }
};


enum class ActionType {
    Move,
    Move2,
    Swap,
    Swap2PutTwo,
};




enum class CandidateRange {
    SQUARE2,
    SQUARE2_LINE3,
    SQUARE3,
    SQUARE3_LINE4,
    SQUARE4,
    FULL_BOARD,
    CAND_RANGE_NB,
};
