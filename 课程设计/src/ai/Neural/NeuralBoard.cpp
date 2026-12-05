#include "NeuralBoard.h"

#include "NeuralPos.h"
#include "NeuralUtils.h"

#include <algorithm>
#include <tuple>

NeuralBoard::NeuralBoard(int boardSize, CandidateRange candRange)
    : boardSize(boardSize)
    , boardCellCount(boardSize * boardSize)
    , moveCount(0)
    , passCount {0, 0}
    , currentSide(BLACK)
    , candidateRange(nullptr)
    , candidateRangeSize(0)
{
    if(boardSize <= 0 || boardSize > MAX_BOARD_SIZE)
        throw std::invalid_argument("invalid board size");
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

NeuralBoard::~NeuralBoard()
{
    delete[] stateInfos;
    delete[] updateCache;
}

template <Rule R>
void NeuralBoard::newGame()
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
    for (Pos i = Pos::FULL_BOARD_START; i < Pos::FULL_BOARD_END; i++) {
        cells[i].piece = i.isInBoard(boardSize, boardSize) ? EMPTY : WALL;

        if (cells[i].piece == EMPTY) {
            setBitKey(i, BLACK);
            setBitKey(i, WHITE);
        }
    }


    StateInfo &st = stateInfos[moveCount];
    st = StateInfo{};

    FOR_EVERY_POSITION(this, pos)
    {
        Cell &c = cells[pos];

        for (int dir = 0; dir < 4; dir++) {
            c.pattern2x[dir] = PatternConfig::lookupPattern<R>(getKeyAt<R>(pos, dir));
        }

        PatternCode pcode[SIDE_NB] = {c.pcode<BLACK>(), c.pcode<WHITE>()};
        c.updatePattern4AndScore(pcode[BLACK], pcode[WHITE]);
        st.p4Count[BLACK][c.pattern4[BLACK]]++;
        st.p4Count[WHITE][c.pattern4[WHITE]]++;
    }
    st.candArea   = CandArea();


    if (candidateRangeSize == 0)
        expandCandArea(centerPos(), size() / 2, 0);


}

template void NeuralBoard::newGame<FREESTYLE>();

template <Rule R, NeuralBoard::MoveType MT>
void NeuralBoard::move(Pos pos)
{
    static_assert((2 * PatternConfig::HalfLineLen<R> + 1) * 4
                      <= std::tuple_size_v<UpdateCache>,
                  "UpdateCache is too small for this rule");

    if (UNLIKELY(pos == Pos::PASS)) {
        if(passMoveCount() >= cellCount()) throw std::logic_error("too many passes");

        StateInfo &st = stateInfos[++moveCount];
        st            = stateInfos[moveCount - 1];
        st.lastMove   = Pos::PASS;

        passCount[currentSide]++;
        currentSide = ~currentSide;


        return;
    }

    if(!pos.valid() || !isEmpty(pos)) throw std::invalid_argument("illegal move");

    UpdateCache &pc = updateCache[moveCount];
    StateInfo   &st = stateInfos[++moveCount];
    st              = stateInfos[moveCount - 1];
    st.lastMove     = pos;
    st.candArea.expand(pos, boardSize, candAreaExpandDist);

    cells[pos].piece = currentSide;
    flipBitKey(pos, currentSide);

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

            c.pattern2x[dir] = PatternConfig::lookupPattern<R>(bitKey[dir]);

            pc[updateCacheIdx].pattern4[BLACK] = c.pattern4[BLACK];
            pc[updateCacheIdx].pattern4[WHITE] = c.pattern4[WHITE];
            pc[updateCacheIdx].score[BLACK]    = c.score[BLACK];
            pc[updateCacheIdx].score[WHITE]    = c.score[WHITE];
            updateCacheIdx++;

            PatternCode pcode[SIDE_NB] = {c.pcode<BLACK>(), c.pcode<WHITE>()};

            st.p4Count[BLACK][c.pattern4[BLACK]]--;
            st.p4Count[WHITE][c.pattern4[WHITE]]--;
            c.updatePattern4AndScore(pcode[BLACK], pcode[WHITE]);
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
    st.p4Count[BLACK][c.pattern4[BLACK]]--;
    st.p4Count[WHITE][c.pattern4[WHITE]]--;

    if (MT != MoveType::NO_EVAL_MULTI)
        currentSide = ~currentSide;

    for (size_t i = 0; i < candidateRangeSize; i++)
        cells[pos + candidateRange[i]].cand++;

    for (Color c : {BLACK, WHITE}) {
        if (!f4CountBeforeMove[c] && p4Count(c, B_FLEX4))
            st.lastFlex4AttackMove[c] = pos;
    }


}

template void NeuralBoard::move<FREESTYLE, NeuralBoard::MoveType::NO_EVAL>(Pos pos);

template <Rule R, NeuralBoard::MoveType MT>
void NeuralBoard::undo()
{
    if(moveCount <= 0) return;
    Pos lastPos = getLastMove();


    if (UNLIKELY(lastPos == Pos::PASS)) {
        currentSide = ~currentSide;
        if(passCount[currentSide] <= 0) throw std::logic_error("pass count underflow");
        passCount[currentSide]--;
        moveCount--;


        return;
    }



    if (MT != MoveType::NO_EVAL_MULTI)
        currentSide = ~currentSide;
    if(get(lastPos) != currentSide) throw std::logic_error("undo side mismatch");

    flipBitKey(lastPos, currentSide);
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
            updateCacheIdx++;
        }

        const int shamt = 2 + 2 * (i == -1);
        bitKey[0] >>= shamt;
        bitKey[1] >>= shamt;
        bitKey[2] >>= shamt;
        bitKey[3] >>= shamt;
    }

    for (size_t i = 0; i < candidateRangeSize; i++)
        cells[lastPos + candidateRange[i]].cand--;


}

template void NeuralBoard::undo<FREESTYLE, NeuralBoard::MoveType::NO_EVAL>();

void NeuralBoard::expandCandArea(Pos pos, int fillDist, int lineDist)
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

