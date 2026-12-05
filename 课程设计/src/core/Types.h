#pragma once
#include <cstdint>


enum class Stone : int8_t {
    Empty = 0,
    Black = 1,
    White = 2
};


struct Point {
    int x, y;
    
    Point() : x(-1), y(-1) {}
    Point(int x_, int y_) : x(x_), y(y_) {}
    
    bool operator==(const Point& other) const {
        return x == other.x && y == other.y;
    }
    
    bool operator!=(const Point& other) const {
        return !(*this == other);
    }
    
    bool isValid() const {
        return x >= 0 && x < 15 && y >= 0 && y < 15;
    }
};


namespace BoardConst {
    constexpr int SIZE = 15;
    constexpr int STRIDE = SIZE + 4;
    constexpr int PADDING = 2;
    constexpr int CANDIDATE_RADIUS = 2;
}
