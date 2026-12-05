#pragma once

#include <cstdint>
#include <cstdlib>
#include <functional>

constexpr int FULL_BOARD_SIZE = 32;

constexpr int FULL_BOARD_CELL_COUNT = FULL_BOARD_SIZE * FULL_BOARD_SIZE;

constexpr int BOARD_BOUNDARY = 5;

constexpr int MAX_BOARD_SIZE = FULL_BOARD_SIZE - 2 * BOARD_BOUNDARY;


struct Pos
{
public:
    int16_t _pos;

    Pos() = default;
    constexpr Pos(int x, int y) : _pos(((y + BOARD_BOUNDARY) << 5) | (x + BOARD_BOUNDARY)) {}
    constexpr explicit Pos(int16_t _pos) : _pos(_pos) {}
    constexpr int x() const { return (_pos & 31) - BOARD_BOUNDARY; }
    constexpr int y() const { return (_pos >> 5) - BOARD_BOUNDARY; }
    constexpr     operator int() const { return _pos; }
    inline bool   valid() const { return _pos >= PASS._pos && _pos < FULL_BOARD_END._pos; }
    inline int    moveIndex() const { return y() * MAX_BOARD_SIZE + x(); }
    inline bool   isInBoard(int boardWidth, int boardHeight) const;

    static const Pos NONE;
    static const Pos PASS;
    static const Pos FULL_BOARD_START;
    static const Pos FULL_BOARD_END;
};

inline constexpr Pos Pos::NONE {0};
inline constexpr Pos Pos::PASS {-1};
inline constexpr Pos Pos::FULL_BOARD_START {0};
inline constexpr Pos Pos::FULL_BOARD_END {FULL_BOARD_CELL_COUNT};


enum Direction : int16_t {
    UP    = -FULL_BOARD_SIZE,
    LEFT  = -1,
    DOWN  = -UP,
    RIGHT = -LEFT,

    UP_LEFT    = UP + LEFT,
    UP_RIGHT   = UP + RIGHT,
    DOWN_LEFT  = DOWN + LEFT,
    DOWN_RIGHT = DOWN + RIGHT
};

constexpr Direction DIRECTION[] = {RIGHT, DOWN, UP_RIGHT, DOWN_RIGHT};




constexpr Pos &operator++(Pos &p)
{
    return p = Pos(p + 1);
}
constexpr Pos &operator--(Pos &p)
{
    return p = Pos(p - 1);
}
constexpr Pos operator++(Pos &p, int)
{
    Pos tmp = p;
    ++p;
    return tmp;
}
constexpr Pos operator--(Pos &p, int)
{
    Pos tmp = p;
    --p;
    return tmp;
}



constexpr Pos operator+(Pos p, Direction i)
{
    return Pos(int(p) + i);
}
constexpr Pos operator-(Pos p, Direction i)
{
    return Pos(int(p) - i);
}
inline Pos &operator+=(Pos &p, Direction i)
{
    return p = Pos(int(p) + i);
}
inline Pos &operator-=(Pos &p, Direction i)
{
    return p = Pos(int(p) - i);
}


inline bool Pos::isInBoard(int boardWidth, int boardHeight) const
{
    int X = x(), Y = y();
    return X >= 0 && X < boardWidth && Y >= 0 && Y < boardHeight;
}



constexpr Direction operator+(Direction d1, Direction d2)
{
    return Direction(int(d1) + int(d2));
}
constexpr Direction operator*(int i, Direction d)
{
    return Direction(i * int(d));
}
constexpr Direction operator*(Direction d, int i)
{
    return Direction(int(d) * i);
}




const Direction RANGE_SQUARE2[] = {
    UP_LEFT * 2,
    UP_LEFT + UP,
    UP * 2,
    UP_RIGHT + UP,
    UP_RIGHT * 2,
    UP_LEFT + LEFT,
    UP_LEFT,
    UP,
    UP_RIGHT,
    UP_RIGHT + RIGHT,
    LEFT * 2,
    LEFT,
    RIGHT,
    RIGHT * 2,
    DOWN_LEFT + LEFT,
    DOWN_LEFT,
    DOWN,
    DOWN_RIGHT,
    DOWN_RIGHT + RIGHT,
    DOWN_LEFT * 2,
    DOWN_LEFT + DOWN,
    DOWN * 2,
    DOWN_RIGHT + DOWN,
    DOWN_RIGHT * 2,
};

const Direction RANGE_SQUARE2_LINE3[] = {
    UP_LEFT * 3,
    UP * 3,
    UP_RIGHT * 3,
    UP_LEFT * 2,
    UP_LEFT + UP,
    UP * 2,
    UP_RIGHT + UP,
    UP_RIGHT * 2,
    UP_LEFT + LEFT,
    UP_LEFT,
    UP,
    UP_RIGHT,
    UP_RIGHT + RIGHT,
    LEFT * 3,
    LEFT * 2,
    LEFT,
    RIGHT,
    RIGHT * 2,
    RIGHT * 3,
    DOWN_LEFT + LEFT,
    DOWN_LEFT,
    DOWN,
    DOWN_RIGHT,
    DOWN_RIGHT + RIGHT,
    DOWN_LEFT * 2,
    DOWN_LEFT + DOWN,
    DOWN * 2,
    DOWN_RIGHT + DOWN,
    DOWN_RIGHT * 2,
    DOWN_LEFT * 3,
    DOWN * 3,
    DOWN_RIGHT * 3,
};

const Direction RANGE_SQUARE3[] = {
    UP_LEFT * 3,
    UP_LEFT * 2 + UP,
    UP_LEFT + UP * 2,
    UP * 3,
    UP_RIGHT + UP * 2,
    UP_RIGHT * 2 + UP,
    UP_RIGHT * 3,
    UP_LEFT * 2 + LEFT,
    UP_LEFT * 2,
    UP_LEFT + UP,
    UP * 2,
    UP_RIGHT + UP,
    UP_RIGHT * 2,
    UP_RIGHT * 2 + RIGHT,
    UP_LEFT + LEFT * 2,
    UP_LEFT + LEFT,
    UP_LEFT,
    UP,
    UP_RIGHT,
    UP_RIGHT + RIGHT,
    UP_RIGHT + RIGHT * 2,
    LEFT * 3,
    LEFT * 2,
    LEFT,
    RIGHT,
    RIGHT * 2,
    RIGHT * 3,
    DOWN_LEFT + LEFT * 2,
    DOWN_LEFT + LEFT,
    DOWN_LEFT,
    DOWN,
    DOWN_RIGHT,
    DOWN_RIGHT + RIGHT,
    DOWN_RIGHT + RIGHT * 2,
    DOWN_LEFT * 2 + LEFT,
    DOWN_LEFT * 2,
    DOWN_LEFT + DOWN,
    DOWN * 2,
    DOWN_RIGHT + DOWN,
    DOWN_RIGHT * 2,
    DOWN_RIGHT * 2 + RIGHT,
    DOWN_LEFT * 3,
    DOWN_LEFT * 2 + DOWN,
    DOWN_LEFT + DOWN * 2,
    DOWN * 3,
    DOWN_RIGHT + DOWN * 2,
    DOWN_RIGHT * 2 + DOWN,
    DOWN_RIGHT * 3,
};

const Direction RANGE_SQUARE3_LINE4[] = {
    UP_LEFT * 4,
    UP * 4,
    UP_RIGHT * 4,

    UP_LEFT * 3,
    UP_LEFT * 2 + UP,
    UP_LEFT + UP * 2,
    UP * 3,
    UP_RIGHT + UP * 2,
    UP_RIGHT * 2 + UP,
    UP_RIGHT * 3,

    UP_LEFT * 2 + LEFT,
    UP_LEFT * 2,
    UP_LEFT + UP,
    UP * 2,
    UP_RIGHT + UP,
    UP_RIGHT * 2,
    UP_RIGHT * 2 + RIGHT,

    UP_LEFT + LEFT * 2,
    UP_LEFT + LEFT,
    UP_LEFT,
    UP,
    UP_RIGHT,
    UP_RIGHT + RIGHT,
    UP_RIGHT + RIGHT * 2,

    LEFT * 4,
    LEFT * 3,
    LEFT * 2,
    LEFT,
    RIGHT,
    RIGHT * 2,
    RIGHT * 3,
    RIGHT * 4,

    DOWN_LEFT + LEFT * 2,
    DOWN_LEFT + LEFT,
    DOWN_LEFT,
    DOWN,
    DOWN_RIGHT,
    DOWN_RIGHT + RIGHT,
    DOWN_RIGHT + RIGHT * 2,

    DOWN_LEFT * 2 + LEFT,
    DOWN_LEFT * 2,
    DOWN_LEFT + DOWN,
    DOWN * 2,
    DOWN_RIGHT + DOWN,
    DOWN_RIGHT * 2,
    DOWN_RIGHT * 2 + RIGHT,

    DOWN_LEFT * 3,
    DOWN_LEFT * 2 + DOWN,
    DOWN_LEFT + DOWN * 2,
    DOWN * 3,
    DOWN_RIGHT + DOWN * 2,
    DOWN_RIGHT * 2 + DOWN,
    DOWN_RIGHT * 3,

    DOWN_LEFT * 4,
    DOWN * 4,
    DOWN_RIGHT * 4,
};

const Direction RANGE_SQUARE4[] = {
    UP_LEFT * 4,
    UP_LEFT * 3 + UP,
    UP_LEFT * 2 + UP * 2,
    UP_LEFT + UP * 3,
    UP * 4,
    UP_RIGHT + UP * 3,
    UP_RIGHT * 2 + UP * 2,
    UP_RIGHT * 3 + UP,
    UP_RIGHT * 4,

    UP_LEFT * 3 + LEFT,
    UP_LEFT * 3,
    UP_LEFT * 2 + UP,
    UP_LEFT + UP * 2,
    UP * 3,
    UP_RIGHT + UP * 2,
    UP_RIGHT * 2 + UP,
    UP_RIGHT * 3,
    UP_RIGHT * 3 + RIGHT,

    UP_LEFT * 2 + LEFT * 2,
    UP_LEFT * 2 + LEFT,
    UP_LEFT * 2,
    UP_LEFT + UP,
    UP * 2,
    UP_RIGHT + UP,
    UP_RIGHT * 2,
    UP_RIGHT * 2 + RIGHT,
    UP_RIGHT * 2 + RIGHT * 2,

    UP_LEFT + LEFT * 3,
    UP_LEFT + LEFT * 2,
    UP_LEFT + LEFT,
    UP_LEFT,
    UP,
    UP_RIGHT,
    UP_RIGHT + RIGHT,
    UP_RIGHT + RIGHT * 2,
    UP_RIGHT + RIGHT * 3,

    LEFT * 4,
    LEFT * 3,
    LEFT * 2,
    LEFT,
    RIGHT,
    RIGHT * 2,
    RIGHT * 3,
    RIGHT * 4,

    DOWN_LEFT + LEFT * 3,
    DOWN_LEFT + LEFT * 2,
    DOWN_LEFT + LEFT,
    DOWN_LEFT,
    DOWN,
    DOWN_RIGHT,
    DOWN_RIGHT + RIGHT,
    DOWN_RIGHT + RIGHT * 2,
    DOWN_RIGHT + RIGHT * 3,

    DOWN_LEFT * 2 + LEFT * 2,
    DOWN_LEFT * 2 + LEFT,
    DOWN_LEFT * 2,
    DOWN_LEFT + DOWN,
    DOWN * 2,
    DOWN_RIGHT + DOWN,
    DOWN_RIGHT * 2,
    DOWN_RIGHT * 2 + RIGHT,
    DOWN_RIGHT * 2 + RIGHT * 2,

    DOWN_LEFT * 3 + LEFT,
    DOWN_LEFT * 3,
    DOWN_LEFT * 2 + DOWN,
    DOWN_LEFT + DOWN * 2,
    DOWN * 3,
    DOWN_RIGHT + DOWN * 2,
    DOWN_RIGHT * 2 + DOWN,
    DOWN_RIGHT * 3,
    DOWN_RIGHT * 3 + RIGHT,

    DOWN_LEFT * 4,
    DOWN_LEFT * 3 + DOWN,
    DOWN_LEFT * 2 + DOWN * 2,
    DOWN_LEFT + DOWN * 3,
    DOWN * 4,
    DOWN_RIGHT + DOWN * 3,
    DOWN_RIGHT * 2 + DOWN * 2,
    DOWN_RIGHT * 3 + DOWN,
    DOWN_RIGHT * 4,
};
