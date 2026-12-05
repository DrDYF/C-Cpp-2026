#pragma once
#include "Types.h"
#include <array>
#include <vector>
#if defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>
#endif

class Board {
public:
    Board();
    

    bool place(Point p, Stone color);
    

    bool undo();
    

    void reset();
    

    Stone at(Point p) const;
    inline static constexpr int LandingDirections[4][2]={{1,0},{0,1},{1,1},{1,-1}};

    void readLandingLine(Point center,int direction,int8_t* line) const;
    

    Stone checkWin() const;
    


    void appendCandidates(std::vector<Point>& out) const;

    template<class Visitor>
    void forEachCandidate(Visitor&& visit) const {
        for(std::size_t word=0;word<candidateBits_.size();++word) {
            for(uint64_t bits=candidateBits_[word];bits;bits&=bits-1) {
                const int id=static_cast<int>(word*64)+candidateLowBit(bits);
                visit(Point(id%BoardConst::SIZE,id/BoardConst::SIZE));
            }
        }
    }
    bool isCandidate(Point p) const;


    Point getLastMove() const { return lastMove_; }
    

    const std::vector<Point>& getHistory() const { return history_; }
    

    uint64_t getHash() const { return hash_; }
    Stone getCurrentPlayer() const;
    
private:

    inline int idx(int x, int y) const {
        return (y + BoardConst::PADDING) * BoardConst::STRIDE + (x + BoardConst::PADDING);
    }
    inline int cellId(int x,int y) const { return y*BoardConst::SIZE+x; }
    void updateCandidate(Point p);
    void updateNeighborCounts(Point p,int delta);
    void setCandidate(int id,bool enabled);
    static int candidateLowBit(uint64_t bits) {
#if defined(__GNUC__) || defined(__clang__)
        return __builtin_ctzll(bits);
#elif defined(_MSC_VER) && (defined(_M_X64) || defined(_M_ARM64))
        unsigned long bit;
        _BitScanForward64(&bit,bits);
        return static_cast<int>(bit);
#else
        int bit=0;
        for(;!(bits&1);bits>>=1) ++bit;
        return bit;
#endif
    }
    bool candidateBit(int id) const { return (candidateBits_[id>>6]>>(id&63))&1ULL; }
    

    bool checkLine(Point p, int dx, int dy, Stone color) const;
    
    std::array<int8_t, BoardConst::STRIDE * BoardConst::STRIDE> cells_;
    std::array<uint8_t,BoardConst::SIZE*BoardConst::SIZE> neighborCounts_{};
    std::array<uint64_t,4> candidateBits_{};
    std::vector<Point> history_;
    Point lastMove_;
    Stone winner_;
    uint64_t hash_ = 0;
};
