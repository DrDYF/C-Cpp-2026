#include "NeuralBoard.h"

#include "NeuralPos.h"
#include "NeuralUtils.h"
#include "NeuralEvaluator.h"

#include <algorithm>
#include <cstring>
#include <tuple>

Board::Board(int boardSize, CandidateRange candRange)
    : boardSize(boardSize)
    , boardCellCount(boardSize * boardSize)
    , moveCount(0)
    , passCount {0, 0}
    , currentSide(BLACK)
    , currentZobristKey(0)
    , candidateRange(nullptr)
    , candidateRangeSize(0)
    , evaluator_(nullptr)
{
    assert(0 < boardSize && boardSize <= MAX_BOARD_SIZE);
    stateInfos  = new StateInfo[1 + boardCellCount * 2] {};
    updateCache = new UpdateCache[1 + boardCellCount * 2];


    switch (candRange) {
    case CandidateRange::SQUARE2:
        candidateRange     = RANGE_SQUARE2;
        candidateRangeSize = arraySize(RANGE_SQUARE2);
        candAreaExpandDist = 2;
        break;
    case CandidateRange::SQUARE2_LINE3:
        candidateRange     = RANGE_SQUARE2_LINE3;
        candidateRangeSize = arraySize(RANGE_SQUARE2_LINE3);
        candAreaExpandDist = 3;
        break;
    case CandidateRange::SQUARE3:
        candidateRange     = RANGE_SQUARE3;
        candidateRangeSize = arraySize(RANGE_SQUARE3);
        candAreaExpandDist = 3;
        break;
    case CandidateRange::SQUARE3_LINE4:
        candidateRange     = RANGE_SQUARE3_LINE4;
        candidateRangeSize = arraySize(RANGE_SQUARE3_LINE4);
        candAreaExpandDist = 3;
        break;
    case CandidateRange::SQUARE4:
        candidateRange     = RANGE_SQUARE4;
        candidateRangeSize = arraySize(RANGE_SQUARE4);
        candAreaExpandDist = 4;
        break;
    default:
        break;
    }
}

Board::~Board()
{
    delete[] stateInfos;
    delete[] updateCache;
}

template <Rule R>
void Board::newGame()
{

    std::fill_n(cells, FULL_BOARD_CELL_COUNT, Cell {});
    std::fill_n(bitKey0, arraySize(bitKey0), 0);
    std::fill_n(bitKey1, arraySize(bitKey1), 0);
    std::fill_n(bitKey2, arraySize(bitKey2), 0);
    std::fill_n(bitKey3, arraySize(bitKey3), 0);


    moveCount         = 0;
    passCount[BLACK]  = 0;
    passCount[WHITE]  = 0;
    currentSide       = BLACK;
    currentZobristKey = Hash::zobrist[BLACK][FULL_BOARD_CELL_COUNT - 1];
    for (Pos i = Pos::FULL_BOARD_START; i < Pos::FULL_BOARD_END; i++) {
        cells[i].piece = i.isInBoard(boardSize, boardSize) ? EMPTY : WALL;

        if (cells[i].piece == EMPTY) {
            setBitKey(i, BLACK);
            setBitKey(i, WHITE);
        }
    }


    StateInfo &st = stateInfos[moveCount];
    std::memset(&st, 0, sizeof(StateInfo));

    Value valueBlack = VALUE_ZERO;
    FOR_EVERY_POSITION(this, pos)
    {
        Cell &c = cells[pos];

        for (int dir = 0; dir < 4; dir++) {
            c.pattern2x[dir] = PatternConfig::lookupPattern<R>(getKeyAt<R>(pos, dir));

            assert(c.pattern2x[dir].patBlack <= F1);
            assert(c.pattern2x[dir].patWhite <= F1);
        }

        PatternCode pcode[SIDE_NB] = {c.pcode<BLACK>(), c.pcode<WHITE>()};
        c.updatePattern4AndScore<R>(pcode[BLACK], pcode[WHITE]);
        st.p4Count[BLACK][c.pattern4[BLACK]]++;
        st.p4Count[WHITE][c.pattern4[WHITE]]++;
        valueBlack += c.valueBlack = Config::getValueBlack(R, pcode[BLACK], pcode[WHITE]);
    }
    st.valueBlack = valueBlack;
    st.candArea   = CandArea();


    if (candidateRangeSize == 0)
        expandCandArea(centerPos(), size() / 2, 0);



    if (evaluator_)
        evaluator_->initEmptyBoard();
}

template void Board::newGame<FREESTYLE>();
template void Board::newGame<STANDARD>();
template void Board::newGame<RENJU>();

template <Rule R, Board::MoveType MT>
void Board::move(Pos pos)
{

    if (UNLIKELY(pos == Pos::PASS)) {
        assert(passMoveCount() < cellCount());

        StateInfo &st = stateInfos[++moveCount];
        st            = stateInfos[moveCount - 1];
        st.lastMove   = Pos::PASS;

        passCount[currentSide]++;
        currentSide = ~currentSide;


        if (MT == MoveType::NORMAL && evaluator_)
            evaluator_->afterPass(*this);
        return;
    }

    assert(pos.valid());
    assert(isEmpty(pos));


    if (MT == MoveType::NORMAL && evaluator_)
        evaluator_->beforeMove(*this, pos);

    UpdateCache &pc = updateCache[moveCount];
    StateInfo   &st = stateInfos[++moveCount];
    st              = stateInfos[moveCount - 1];
    st.lastMove     = pos;
    st.candArea.expand(pos, boardSize, candAreaExpandDist);

    cells[pos].piece = currentSide;
    currentZobristKey ^= Hash::zobrist[currentSide][pos];
    flipBitKey(pos, currentSide);

    Value deltaValueBlack            = VALUE_ZERO;
    int   f4CountBeforeMove[SIDE_NB] = {p4Count(BLACK, B_FLEX4), p4Count(WHITE, B_FLEX4)};
    int   updateCacheIdx             = 0;

    constexpr int L         = PatternConfig::HalfLineLen<R>;
    int           x         = pos.x() + BOARD_BOUNDARY;
    int           y         = pos.y() + BOARD_BOUNDARY;
    uint64_t      bitKey[4] = {
        rotr(bitKey0[y], 2 * (x - 2 * L)),
        rotr(bitKey1[x], 2 * (y - 2 * L)),
        rotr(bitKey2[x + y], 2 * (x - 2 * L)),
        rotr(bitKey3[FULL_BOARD_SIZE - 1 - x + y], 2 * (x - 2 * L)),
    };

    for (int i = -L; i <= L; i += 1 + (i == -1)) {
        for (int dir = 0; dir < 4; dir++) {
            Pos   posi = pos + DIRECTION[dir] * i;
            Cell &c    = cells[posi];
            if (c.piece != EMPTY)
                continue;

            if constexpr (MT == MoveType::NORMAL || MT == MoveType::NO_EVALUATOR) {
                deltaValueBlack -= c.valueBlack;
            }

            c.pattern2x[dir] = PatternConfig::lookupPattern<R>(bitKey[dir]);

            pc[updateCacheIdx].pattern4[BLACK] = c.pattern4[BLACK];
            pc[updateCacheIdx].pattern4[WHITE] = c.pattern4[WHITE];
            pc[updateCacheIdx].score[BLACK]    = c.score[BLACK];
            pc[updateCacheIdx].score[WHITE]    = c.score[WHITE];
            if constexpr (MT == MoveType::NORMAL || MT == MoveType::NO_EVALUATOR) {
                pc[updateCacheIdx].valueBlack = c.valueBlack;
            }
            updateCacheIdx++;

            PatternCode pcode[SIDE_NB] = {c.pcode<BLACK>(), c.pcode<WHITE>()};

            if constexpr (MT == MoveType::NORMAL || MT == MoveType::NO_EVALUATOR) {
                deltaValueBlack += c.valueBlack =
                    Config::getValueBlack(R, pcode[BLACK], pcode[WHITE]);
            }

            st.p4Count[BLACK][c.pattern4[BLACK]]--;
            st.p4Count[WHITE][c.pattern4[WHITE]]--;
            c.updatePattern4AndScore<R>(pcode[BLACK], pcode[WHITE]);
            st.p4Count[BLACK][c.pattern4[BLACK]]++;
            st.p4Count[WHITE][c.pattern4[WHITE]]++;

            if (c.pattern4[BLACK] >= C_BLOCK4_FLEX3)
                st.lastPattern4Move[BLACK][c.pattern4[BLACK] - C_BLOCK4_FLEX3] = posi;
            if (c.pattern4[WHITE] >= C_BLOCK4_FLEX3)
                st.lastPattern4Move[WHITE][c.pattern4[WHITE] - C_BLOCK4_FLEX3] = posi;
        }

        const int shamt = 2 + 2 * (i == -1);
        bitKey[0] >>= shamt;
        bitKey[1] >>= shamt;
        bitKey[2] >>= shamt;
        bitKey[3] >>= shamt;
    }

    const Cell &c = cell(pos);
    if (MT == MoveType::NORMAL || MT == MoveType::NO_EVALUATOR) {
        st.valueBlack += deltaValueBlack - c.valueBlack;
    }
    st.p4Count[BLACK][c.pattern4[BLACK]]--;
    st.p4Count[WHITE][c.pattern4[WHITE]]--;

    if (MT != MoveType::NO_EVAL_MULTI)
        currentSide = ~currentSide;

    assert(updateCacheIdx <= std::tuple_size_v<UpdateCache>);

    for (size_t i = 0; i < candidateRangeSize; i++)
        cells[pos + candidateRange[i]].cand++;

    for (Color c : {BLACK, WHITE}) {
        if (!f4CountBeforeMove[c] && p4Count(c, B_FLEX4))
            st.lastFlex4AttackMove[c] = pos;
    }


    if (MT == MoveType::NORMAL && evaluator_)
        evaluator_->afterMove(*this, pos);
}

template void Board::move<FREESTYLE, Board::MoveType::NORMAL>(Pos pos);
template void Board::move<FREESTYLE, Board::MoveType::NO_EVAL>(Pos pos);
template void Board::move<STANDARD, Board::MoveType::NORMAL>(Pos pos);
template void Board::move<STANDARD, Board::MoveType::NO_EVAL>(Pos pos);
template void Board::move<RENJU, Board::MoveType::NORMAL>(Pos pos);
template void Board::move<RENJU, Board::MoveType::NO_EVAL>(Pos pos);

template <Rule R, Board::MoveType MT>
void Board::undo()
{
    assert(moveCount > 0);
    Pos lastPos = getLastMove();


    if (UNLIKELY(lastPos == Pos::PASS)) {
        currentSide = ~currentSide;
        assert(passCount[currentSide] > 0);
        passCount[currentSide]--;
        moveCount--;


        if (MT == MoveType::NORMAL && evaluator_)
            evaluator_->afterUndoPass(*this);
        return;
    }


    if (MT == MoveType::NORMAL && evaluator_)
        evaluator_->beforeUndo(*this, lastPos);

    if (MT != MoveType::NO_EVAL_MULTI)
        currentSide = ~currentSide;
    assert(get(lastPos) == currentSide);

    flipBitKey(lastPos, currentSide);
    currentZobristKey ^= Hash::zobrist[currentSide][lastPos];
    cells[lastPos].piece = EMPTY;

    moveCount--;
    const UpdateCache &pc             = updateCache[moveCount];
    int                updateCacheIdx = 0;

    constexpr int L         = PatternConfig::HalfLineLen<R>;
    int           x         = lastPos.x() + BOARD_BOUNDARY;
    int           y         = lastPos.y() + BOARD_BOUNDARY;
    uint64_t      bitKey[4] = {
        rotr(bitKey0[y], 2 * (x - 2 * L)),
        rotr(bitKey1[x], 2 * (y - 2 * L)),
        rotr(bitKey2[x + y], 2 * (x - 2 * L)),
        rotr(bitKey3[FULL_BOARD_SIZE - 1 - x + y], 2 * (x - 2 * L)),
    };

    for (int i = -L; i <= L; i += 1 + (i == -1)) {
        for (int dir = 0; dir < 4; dir++) {
            Pos   posi = lastPos + DIRECTION[dir] * i;
            Cell &c    = cells[posi];
            if (c.piece != EMPTY)
                continue;

            c.pattern2x[dir]  = PatternConfig::lookupPattern<R>(bitKey[dir]);
            c.pattern4[BLACK] = pc[updateCacheIdx].pattern4[BLACK];
            c.pattern4[WHITE] = pc[updateCacheIdx].pattern4[WHITE];
            c.score[BLACK]    = pc[updateCacheIdx].score[BLACK];
            c.score[WHITE]    = pc[updateCacheIdx].score[WHITE];
            if constexpr (MT == MoveType::NORMAL || MT == MoveType::NO_EVALUATOR) {
                c.valueBlack = pc[updateCacheIdx].valueBlack;
            }
            updateCacheIdx++;
        }

        const int shamt = 2 + 2 * (i == -1);
        bitKey[0] >>= shamt;
        bitKey[1] >>= shamt;
        bitKey[2] >>= shamt;
        bitKey[3] >>= shamt;
    }

    assert(updateCacheIdx <= std::tuple_size_v<UpdateCache>);

    for (size_t i = 0; i < candidateRangeSize; i++)
        cells[lastPos + candidateRange[i]].cand--;


    if (MT == MoveType::NORMAL && evaluator_)
        evaluator_->afterUndo(*this, lastPos);
}

template void Board::undo<FREESTYLE, Board::MoveType::NORMAL>();
template void Board::undo<FREESTYLE, Board::MoveType::NO_EVAL>();
template void Board::undo<STANDARD, Board::MoveType::NORMAL>();
template void Board::undo<STANDARD, Board::MoveType::NO_EVAL>();
template void Board::undo<RENJU, Board::MoveType::NORMAL>();
template void Board::undo<RENJU, Board::MoveType::NO_EVAL>();

bool Board::checkForbiddenPoint(Pos pos) const
{
    const Cell &fpCell = cell(pos);
    if (fpCell.pattern4[BLACK] != FORBID)
        return false;




    int winByFour = 0;
    for (int dir = 0; dir < 4; dir++) {

        if (fpCell.pattern2x[dir].patBlack == OL)
            return true;

        else if (fpCell.pattern2x[dir].patBlack == B4 || fpCell.pattern2x[dir].patBlack == F4) {
            if (++winByFour >= 2)
                return true;
        }
    }



    Board &board    = const_cast<Board &>(*this);
    Color  prevSide = board.currentSide;

    board.currentSide = BLACK;
    board.move<Rule::RENJU, MoveType::NO_EVAL_MULTI>(pos);

    constexpr int MaxFindDist = 4;
    int           winByThree  = 0;

    for (int dir = 0; dir < 4; dir++) {

        Pattern p = fpCell.pattern2x[dir].patBlack;


        if (p != F3 && p != F3S)
            continue;

        Pos posi = pos;
        for (int i = 0; i < MaxFindDist; i++) {
            posi -= DIRECTION[dir];

            if (const Cell &c = cell(posi); c.piece == EMPTY) {
                if (c.pattern4[BLACK] == B_FLEX4 || c.pattern(BLACK, dir) == F5
                    || c.pattern4[BLACK] == FORBID && c.pattern(BLACK, dir) == F4
                           && !checkForbiddenPoint(posi)) {
                    winByThree++;
                    goto next_direction;
                }
                break;
            }
            else if (c.piece != BLACK)
                break;
        }
        posi = pos;
        for (int i = 0; i < MaxFindDist; i++) {
            posi += DIRECTION[dir];

            if (const Cell &c = cell(posi); c.piece == EMPTY) {
                if (c.pattern4[BLACK] == B_FLEX4 || c.pattern(BLACK, dir) == F5
                    || c.pattern4[BLACK] == FORBID && c.pattern(BLACK, dir) == F4
                           && !checkForbiddenPoint(posi)) {
                    winByThree++;
                    goto next_direction;
                }
                break;
            }
            else if (c.piece != BLACK)
                break;
        }

    next_direction:
        if (winByThree >= 2)
            break;
    }

    board.undo<Rule::RENJU, MoveType::NO_EVAL_MULTI>();
    board.currentSide = prevSide;

    return winByThree >= 2;
}

Pos Board::getLastActualMoveOfSide(Color side) const
{
    assert(side == BLACK || side == WHITE);

    for (int reverseIdx = 0; reverseIdx < moveCount; reverseIdx++) {
        Pos move = getRecentMove(reverseIdx);
        if (move == Pos::PASS)
            continue;
        if (get(move) == side)
            return move;
    }

    return Pos::NONE;
}

void Board::expandCandArea(Pos pos, int fillDist, int lineDist)
{
    CandArea &area = stateInfos[moveCount].candArea;
    int       x = pos.x(), y = pos.y();

    auto candCondition = [&](Pos p) {
        return p >= 0 && p < FULL_BOARD_CELL_COUNT && isEmpty(p) && !cell(p).isCandidate();
    };

    area.expand(pos, boardSize, std::max(fillDist, lineDist));

    for (int i = std::max(3, fillDist + 1); i <= lineDist; i++) {
        for (int dir = 0; dir < 4; dir++) {
            Pos posi = pos + DIRECTION[dir] * i;
            if (candCondition(posi))
                cells[posi].cand++;
        }
    }
    for (int xi = -fillDist; xi <= fillDist; xi++) {
        for (int yi = -fillDist; yi <= fillDist; yi++) {
            Pos posi {x + xi, y + yi};
            if (candCondition(posi))
                cells[posi].cand++;
        }
    }
}

#define ZOBRISH_SEED 0xa52ca39782739747ULL

namespace Hash {


HashKey zobrist[SIDE_NB][FULL_BOARD_CELL_COUNT];
HashKey zobristSide[SIDE_NB];



void initZobrish(uint64_t seed)
{
    PRNG prng {seed};

    for (int i = 0; i < FULL_BOARD_CELL_COUNT; i++) {
        zobrist[BLACK][i] = prng();
        zobrist[WHITE][i] = prng();
    }

    zobristSide[BLACK] = prng();
    zobristSide[WHITE] = prng();
}

const auto init = []() {
    initZobrish(ZOBRISH_SEED);
    return true;
}();

}
