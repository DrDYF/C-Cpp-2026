#pragma once

#include "NeuralConfig.h"
#include "NeuralPlatform.h"
#include "NeuralPos.h"
#include "NeuralTypes.h"
#include "NeuralPattern.h"

#include <array>
#include <stdexcept>

#define FOR_EVERY_POSITION(board, pos)                                   \
    for (Pos pos = (board)->startPos(); pos <= (board)->endPos(); pos++) \
        if ((board)->get(pos) != WALL)

#define FOR_EVERY_EMPTY_POS(board, pos)                                  \
    for (Pos pos = (board)->startPos(); pos <= (board)->endPos(); pos++) \
        if ((board)->isEmpty(pos))

#define FOR_EVERY_CANDAREA_POS(board, pos, candArea) \
    for (int8_t _y = (candArea).y0,                  \
                y1 = (candArea).y1,                  \
                x0 = (candArea).x0,                  \
                x1 = (candArea).x1,                  \
                _x = x0;                             \
         _y <= y1;                                   \
         _y++, _x = x0)                              \
        for (Pos pos {_x, _y}; _x <= x1; _x++, pos++)

#define FOR_EVERY_CAND_POS(board, pos)                                \
    FOR_EVERY_CANDAREA_POS(board, pos, (board)->stateInfo().candArea) \
    if ((board)->isEmpty(pos) && (board)->cell(pos).isCandidate())



struct CandArea
{
    int8_t x0, y0, x1, y1;

    CandArea() : x0(INT8_MAX), y0(INT8_MAX), x1(INT8_MIN), y1(INT8_MIN) {}
    CandArea(int8_t x0, int8_t y0, int8_t x1, int8_t y1) : x0(x0), y0(y0), x1(x1), y1(y1) {}


    void expand(Pos pos, int boardSize, int dist)
    {
        int x = pos.x(), y = pos.y();

        x0 = std::min((int)x0, std::max(x - dist, 0));
        y0 = std::min((int)y0, std::max(y - dist, 0));
        x1 = std::max((int)x1, std::min(x + dist, boardSize - 1));
        y1 = std::max((int)y1, std::min(y + dist, boardSize - 1));
    }
};


struct StateInfo
{
    CandArea candArea;
    Pos      lastMove;
    Pos      lastFlex4AttackMove[SIDE_NB];
    Pos      lastPattern4Move[SIDE_NB][3];
    uint16_t p4Count[SIDE_NB][PATTERN4_NB];



    Pos lastPattern4(Color side, Pattern4 p4) const
    {
        if(p4 < C_BLOCK4_FLEX3 || p4 > A_FIVE) return Pos::NONE;
        return lastPattern4Move[side][p4 - C_BLOCK4_FLEX3];
    }
};



struct Cell
{
    Color     piece;
    uint8_t   cand;
    Pattern4  pattern4[SIDE_NB];
    Score     score[SIDE_NB];
    Pattern2x pattern2x[4];


    bool isCandidate() const { return cand > 0; }


    Pattern pattern(Color c, int dir) const
    {
        if(c != BLACK && c != WHITE) return DEAD;
        return c == BLACK ? pattern2x[dir].patBlack : pattern2x[dir].patWhite;
    }


    template <Color C>
    PatternCode pcode() const
    {
        static_assert(C == BLACK || C == WHITE);
        if constexpr (C == BLACK)
            return PatternConfig::PCODE[pattern2x[0].patBlack][pattern2x[1].patBlack]
                                       [pattern2x[2].patBlack][pattern2x[3].patBlack];
        else
            return PatternConfig::PCODE[pattern2x[0].patWhite][pattern2x[1].patWhite]
                                       [pattern2x[2].patWhite][pattern2x[3].patWhite];
    }


    void updatePattern4AndScore(PatternCode pcodeBlack, PatternCode pcodeWhite)
    {
        Pattern4Score p4ScoreBlack = Config::getP4Score(pcodeBlack);
        Pattern4Score p4ScoreWhite = Config::getP4Score(pcodeWhite);
        pattern4[BLACK]            = (Pattern4)p4ScoreBlack;
        pattern4[WHITE]            = (Pattern4)p4ScoreWhite;
        score[BLACK]               = p4ScoreBlack.scoreSelf() + p4ScoreWhite.scoreOppo();
        score[WHITE]               = p4ScoreWhite.scoreSelf() + p4ScoreBlack.scoreOppo();
    }
};

class NeuralBoard
{
public:

    enum class MoveType { NO_EVAL, NO_EVAL_MULTI };

    explicit NeuralBoard(int boardSize, CandidateRange candRange = Config::DefaultCandidateRange);
    NeuralBoard(const NeuralBoard &) = delete;
    ~NeuralBoard();

    template <Rule R>
    void newGame();

    template <Rule R, MoveType MT = MoveType::NO_EVAL>
    void move(Pos pos);

    template <Rule R, MoveType MT = MoveType::NO_EVAL>
    void undo();

    void newGame(Rule rule);

    void move(Rule rule, Pos pos);

    void undo(Rule rule);







    void flipSide() { currentSide = ~currentSide; }





    inline const Cell &cell(Pos pos) const
    {
        if(pos < 0 || pos >= FULL_BOARD_CELL_COUNT) return wallCell();
        return cells[pos];
    }


    inline Color get(Pos pos) const
    {
        return cell(pos).piece;
    }


    bool isInBoard(Pos pos) const { return pos.isInBoard(boardSize, boardSize); }



    bool isEmpty(Pos pos) const { return get(pos) == EMPTY; }


    bool isLegal(Pos pos) const { return pos.valid() && (isEmpty(pos) || pos == Pos::PASS); }





    template <Rule R>
    uint64_t getKeyAt(Pos pos, int dir) const;




    int                    size() const { return boardSize; }
    int                    cellCount() const { return boardCellCount; }
    Pos                    centerPos() const { return {boardSize / 2, boardSize / 2}; }
    Pos                    startPos() const { return {0, 0}; }
    Pos                    endPos() const { return {boardSize - 1, boardSize - 1}; }




    int   ply() const { return moveCount; };
    int   nonPassMoveCount() const { return moveCount - passMoveCount(); }
    int   passMoveCount() const { return passCount[BLACK] + passCount[WHITE]; }
    int   passMoveCountOfSide(Color side) const { return passCount[side]; }
    int   movesLeft() const { return boardCellCount - nonPassMoveCount(); };
    Color sideToMove() const { return currentSide; }


    uint16_t p4Count(Color side, Pattern4 p4) const { return stateInfo().p4Count[side][p4]; }






    inline Pos getHistoryMove(int moveIndex) const
    {
        if(moveIndex < 0 || moveIndex >= moveCount) return Pos::NONE;
        return stateInfos[moveIndex + 1].lastMove;
    }


    inline Pos getRecentMove(int reverseIndex) const
    {
        if(reverseIndex < 0) return Pos::NONE;
        int index = moveCount - reverseIndex;
        return index <= 0 ? Pos::NONE : stateInfos[index].lastMove;
    }


    inline const StateInfo &stateInfo(int reverseIndex = 0) const
    {
        if(reverseIndex < 0 || reverseIndex > moveCount) return emptyState();
        return stateInfos[moveCount - reverseIndex];
    }


    Pos getLastMove() const { return getRecentMove(0); }











    void expandCandArea(Pos pos, int fillDist, int lineDist);

private:
    struct SingleCellUpdateCache
    {
        Pattern4 pattern4[SIDE_NB];
        Score    score[SIDE_NB];
        };
    // 15×15 标准/连珠规则下 (2*5+1)*4=44 项，留 4 项余量。
    using UpdateCache = std::array<SingleCellUpdateCache, 48>;

    static const Cell &wallCell()
    {
        static const Cell wall = [] {
            Cell c {};
            c.piece = WALL;
            return c;
        }();
        return wall;
    }

    static const StateInfo &emptyState()
    {
        static const StateInfo empty {};
        return empty;
    }

    Cell cells[FULL_BOARD_CELL_COUNT];


    uint64_t bitKey0[FULL_BOARD_SIZE];
    uint64_t bitKey1[FULL_BOARD_SIZE];
    uint64_t bitKey2[FULL_BOARD_SIZE * 2 - 1];
    uint64_t bitKey3[FULL_BOARD_SIZE * 2 - 1];

    int                    boardSize;
    int                    boardCellCount;
    int                    moveCount;
    int                    passCount[SIDE_NB];
    Color                  currentSide;
    StateInfo             *stateInfos;
    UpdateCache           *updateCache;
    const Direction       *candidateRange;
    uint32_t               candidateRangeSize;
    uint32_t               candAreaExpandDist = 2;

    void setBitKey(Pos pos, Color c);
    void flipBitKey(Pos pos, Color c);
};


inline void NeuralBoard::setBitKey(Pos pos, Color c)
{
    if(c != BLACK && c != WHITE) return;
    int x = pos.x() + BOARD_BOUNDARY;
    int y = pos.y() + BOARD_BOUNDARY;
    if(x < 0 || x >= FULL_BOARD_SIZE || y < 0 || y >= FULL_BOARD_SIZE) return;

    const uint64_t mask = 0x1 + c;
    bitKey0[y] |= mask << (2 * x);
    bitKey1[x] |= mask << (2 * y);
    bitKey2[x + y] |= mask << (2 * x);
    bitKey3[FULL_BOARD_SIZE - 1 - x + y] |= mask << (2 * x);
}


inline void NeuralBoard::flipBitKey(Pos pos, Color c)
{
    if(c != BLACK && c != WHITE) return;
    int x = pos.x() + BOARD_BOUNDARY;
    int y = pos.y() + BOARD_BOUNDARY;
    if(x < 0 || x >= FULL_BOARD_SIZE || y < 0 || y >= FULL_BOARD_SIZE) return;

    const uint64_t mask = 0x1 + c;
    bitKey0[y] ^= mask << (2 * x);
    bitKey1[x] ^= mask << (2 * y);
    bitKey2[x + y] ^= mask << (2 * x);
    bitKey3[FULL_BOARD_SIZE - 1 - x + y] ^= mask << (2 * x);
}

template <Rule R>
inline uint64_t NeuralBoard::getKeyAt(Pos pos, int dir) const
{
    if(dir < 0 || dir >= 4) return 0;

    constexpr int L = PatternConfig::HalfLineLen<R>;
    int           x = pos.x() + BOARD_BOUNDARY;
    int           y = pos.y() + BOARD_BOUNDARY;

    switch (dir) {
    default:
    case 0: return rotr(bitKey0[y], 2 * (x - L));
    case 1: return rotr(bitKey1[x], 2 * (y - L));
    case 2: return rotr(bitKey2[x + y], 2 * (x - L));
    case 3: return rotr(bitKey3[FULL_BOARD_SIZE - 1 - x + y], 2 * (x - L));
    }
}

inline void NeuralBoard::newGame(Rule rule)
{
    if(rule != FREESTYLE) throw std::invalid_argument("only freestyle is supported");
    newGame<FREESTYLE>();
}

inline void NeuralBoard::move(Rule rule, Pos pos)
{
    if(rule != FREESTYLE) throw std::invalid_argument("only freestyle is supported");
    move<FREESTYLE>(pos);
}

inline void NeuralBoard::undo(Rule rule)
{
    if(rule != FREESTYLE) throw std::invalid_argument("only freestyle is supported");
    undo<FREESTYLE>();
}
