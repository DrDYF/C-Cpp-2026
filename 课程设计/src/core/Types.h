#pragma once
#include <cstdint>


namespace BoardConst {
    constexpr int SIZE = 15;
    constexpr int STRIDE = SIZE + 4;
    constexpr int PADDING = 2;
    constexpr int CANDIDATE_RADIUS = 2;
}


enum class Stone : int8_t {
    Empty = 0,
    Black = 1,
    White = 2
};


struct Point {
    int x, y;

    constexpr Point() : x(-1), y(-1) {}
    constexpr Point(int x_, int y_) : x(x_), y(y_) {}

    constexpr bool operator==(const Point& other) const {
        return x == other.x && y == other.y;
    }

    constexpr bool operator!=(const Point& other) const {
        return !(*this == other);
    }

    constexpr bool isValid() const {
        return x >= 0 && x < BoardConst::SIZE && y >= 0 && y < BoardConst::SIZE;
    }
};


constexpr int pointToId(Point p) {
    return p.y * BoardConst::SIZE + p.x;
}


constexpr Point idToPoint(int id) {
    return {id % BoardConst::SIZE, id / BoardConst::SIZE};
}
