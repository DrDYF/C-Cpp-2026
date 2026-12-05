#include "NeuralPattern.h"

#include "NeuralConfig.h"
#include "NeuralUtils.h"

#include <array>
#include <cassert>
#include <tuple>

namespace {

using PatternConfig::HalfLineLen;
using PatternConfig::KeyCnt;



enum ColorFlag { SELF, OPPO, EMPT };


template <Rule R>
constexpr int LineLen = HalfLineLen<R> * 2 + 1;


template <Rule R>
struct Line : std::array<ColorFlag, LineLen<R>>
{
    explicit Line() = default;


    explicit Line(uint64_t key, Color self);
};


template <Rule R>
struct PatternMemo : std::array<Pattern, power(3, LineLen<R>)>
{

    static constexpr Pattern NilPat = Pattern(0xff);

    PatternMemo() { this->fill(NilPat); }
    Pattern &get(const Line<R> &line);
};



template <Rule R>
constexpr std::tuple<int, int, int, int> countLine(const Line<R> &line);


template <Rule R>
constexpr Line<R> shiftLine(const Line<R> &line, int i);


template <Rule R, Color Side>
constexpr Pattern getPattern(PatternMemo<R> &patMemo, const Line<R> &line);


template <Rule R>
void fillPattern2xLUT(Pattern2x pattern2x[KeyCnt<R>]);



template <bool Forbid>
Pattern4 getPattern4(Pattern p1, Pattern p2, Pattern p3, Pattern p4);


template <bool Forbid>
void fillPattern4LUT(Pattern4Score p4Score[PCODE_NB]);


void fillPatternCodeLUT(PatternCode pcode[PATTERN_NB][PATTERN_NB][PATTERN_NB][PATTERN_NB]);


template <Rule R>
void fillDefenceLUT(uint8_t defence[KeyCnt<R>][2]);

}

namespace PatternConfig {

Pattern2x   PATTERN2x[KeyCnt<FREESTYLE>];
Pattern2x   PATTERN2xStandard[KeyCnt<STANDARD>];
Pattern2x   PATTERN2xRenju[KeyCnt<RENJU>];
PatternCode PCODE[PATTERN_NB][PATTERN_NB][PATTERN_NB][PATTERN_NB];
uint8_t     DEFENCE[KeyCnt<FREESTYLE>][2];
uint8_t     DEFENCEStandard[KeyCnt<STANDARD>][2];
uint8_t     DEFENCERenju[KeyCnt<RENJU>][2];


const auto init = []() {
    fillPatternCodeLUT(PCODE);

    fillPattern2xLUT<FREESTYLE>(PATTERN2x);
    fillPattern2xLUT<STANDARD>(PATTERN2xStandard);
    fillPattern2xLUT<RENJU>(PATTERN2xRenju);

    fillPattern4LUT<false>(Config::P4SCORES[FREESTYLE]);
    fillPattern4LUT<false>(Config::P4SCORES[STANDARD]);
    fillPattern4LUT<true>(Config::P4SCORES[RENJU + BLACK]);
    fillPattern4LUT<false>(Config::P4SCORES[RENJU + WHITE]);

    fillDefenceLUT<FREESTYLE>(DEFENCE);
    fillDefenceLUT<STANDARD>(DEFENCEStandard);
    fillDefenceLUT<RENJU>(DEFENCERenju);
    return true;
}();

}

namespace {

template <Rule R>
Line<R>::Line(uint64_t key, Color self)
{
    assert(self == BLACK || self == WHITE);
    constexpr auto Mid = HalfLineLen<R>;

    for (int i = 0; i < LineLen<R>; i++) {
        bool c[2];
        if (i < Mid) {
            c[BLACK] = (key >> (2 * i)) & (0x1 + BLACK);
            c[WHITE] = (key >> (2 * i)) & (0x1 + WHITE);
        }
        else if (i > Mid) {
            c[BLACK] = (key >> (2 * (i - 1))) & (0x1 + BLACK);
            c[WHITE] = (key >> (2 * (i - 1))) & (0x1 + WHITE);
        }

        if (i == Mid)
            (*this)[i] = SELF;
        else
            (*this)[i] = c[BLACK] && c[WHITE] ? EMPT : c[~self] ? SELF : OPPO;
    }
}

template <Rule R>
Pattern &PatternMemo<R>::get(const Line<R> &line)
{


    uint32_t code = 0;
    for (int i = 0; i < LineLen<R>; i++) {
        code = code * 3 + uint32_t(line[i]);
    }
    return (*this)[code];
}

template <Rule R>
constexpr std::tuple<int, int, int, int> countLine(const Line<R> &line)
{
    constexpr auto Mid = LineLen<R> / 2;

    int realLen = 1, fullLen = 1;
    int realLenInc = 1;
    int start = Mid, end = Mid;

    for (int i = Mid - 1; i >= 0; i--) {
        if (line[i] == SELF)
            realLen += realLenInc;
        else if (line[i] == OPPO)
            break;
        else
            realLenInc = 0;

        fullLen++;
        start = i;
    }

    realLenInc = 1;

    for (int i = Mid + 1; i < LineLen<R>; i++) {
        if (line[i] == SELF)
            realLen += realLenInc;
        else if (line[i] == OPPO)
            break;
        else
            realLenInc = 0;

        fullLen++;
        end = i;
    }

    return std::make_tuple(realLen, fullLen, start, end);
}

template <Rule R>
constexpr Line<R> shiftLine(const Line<R> &line, int i)
{
    constexpr auto Len = LineLen<R>;

    Line<R> shiftedLine;
    for (int j = 0; j < Len; j++) {
        int idx        = j + i - Len / 2;
        shiftedLine[j] = idx >= 0 && idx < Len ? line[idx] : OPPO;
    }
    return shiftedLine;
}

template <Rule R, Color Side>
constexpr Pattern getPattern(PatternMemo<R> &patMemo, const Line<R> &line)
{
























    constexpr auto Mid           = LineLen<R> / 2;
    constexpr bool CheckOverline = R == Rule::STANDARD || (R == Rule::RENJU && Side == BLACK);

    Pattern &patMemorized = patMemo.get(line);
    if (patMemorized != patMemo.NilPat)
        return patMemorized;

    auto [realLen, fullLen, start, end] = countLine<R>(line);
    Pattern p                           = DEAD;

    if (CheckOverline && realLen >= 6)
        p = OL;
    else if (realLen >= 5)
        p = F5;
    else if (fullLen < 5)
        p = DEAD;
    else {
        int patCnt[PATTERN_NB] = {0};
        int f5Idx[2]           = {0};

        for (int i = start; i <= end; i++) {
            if (line[i] == EMPT) {
                Line<R> sl = shiftLine<R>(line, i);
                sl[Mid]    = SELF;

                Pattern slp = getPattern<R, Side>(patMemo, sl);
                if (slp == F5 && patCnt[F5] < arraySize(f5Idx))
                    f5Idx[patCnt[F5]] = i;
                patCnt[slp]++;
            }
        }

        if (patCnt[F5] >= 2) {
            p = F4;
            if constexpr (R == Rule::RENJU && Side == BLACK) {








                if (f5Idx[1] - f5Idx[0] < 5)
                    p = OL;
            }
        }
        else if (patCnt[F5])
            p = B4;
        else if (patCnt[F4] >= 2)
            p = F3S;
        else if (patCnt[F4])
            p = F3;
        else if (patCnt[B4])
            p = B3;
        else if (patCnt[F3S] + patCnt[F3] >= 4)
            p = F2B;
        else if (patCnt[F3S] + patCnt[F3] >= 3)
            p = F2A;
        else if (patCnt[F3S] + patCnt[F3])
            p = F2;
        else if (patCnt[B3])
            p = B2;
        else if (patCnt[F2] + patCnt[F2A] + patCnt[F2B])
            p = F1;
        else if (patCnt[B2])
            p = B1;
    }

    return patMemorized = p;
}

template <Rule R>
void fillPattern2xLUT(Pattern2x pattern2x[KeyCnt<R>])
{
    constexpr auto Mid = HalfLineLen<R>;
    PatternMemo<R> memoBlack, memoWhite;

    for (uint32_t key = 0; key < KeyCnt<R>; key++) {
        Line<R> lineBlack(key, BLACK), lineWhite(key, WHITE);

        pattern2x[key].patBlack = getPattern<R, BLACK>(memoBlack, lineBlack);
        pattern2x[key].patWhite = getPattern<R, WHITE>(memoWhite, lineWhite);
    }
}

template <bool Forbid>
Pattern4 getPattern4(Pattern p1, Pattern p2, Pattern p3, Pattern p4)
{
    int n[PATTERN_NB] = {0};
    n[p1]++;
    n[p2]++;
    n[p3]++;
    n[p4]++;

    if (n[F5] >= 1)
        return A_FIVE;


    if constexpr (Forbid) {
        if (n[OL] >= 1)
            return FORBID;
        if (n[F4] + n[B4] >= 2)
            return FORBID;
        if (n[F3] + n[F3S] >= 2)
            return FORBID;
    }

    if (n[B4] >= 2)
        return B_FLEX4;
    if (n[F4] >= 1)
        return B_FLEX4;
    if (n[B4] >= 1) {
        if (n[F3] >= 1 || n[F3S] >= 1)
            return C_BLOCK4_FLEX3;
        if (n[B3] >= 1)
            return D_BLOCK4_PLUS;
        if (n[F2] + n[F2A] + n[F2B] >= 1)
            return D_BLOCK4_PLUS;
        else
            return E_BLOCK4;
    }
    if (n[F3] >= 1 || n[F3S] >= 1) {
        if (n[F3] + n[F3S] >= 2)
            return F_FLEX3_2X;
        if (n[B3] >= 1)
            return G_FLEX3_PLUS;
        if (n[F2] + n[F2A] + n[F2B] >= 1)
            return G_FLEX3_PLUS;
        else
            return H_FLEX3;
    }
    if (n[B3] >= 1) {
        if (n[B3] >= 2)
            return I_BLOCK3_PLUS;
        if (n[F2] + n[F2A] + n[F2B] >= 1)
            return I_BLOCK3_PLUS;
    }
    if (n[F2] + n[F2A] + n[F2B] >= 2)
        return J_FLEX2_2X;
    if (n[B3] >= 1)
        return K_BLOCK3;
    if (n[F2] + n[F2A] + n[F2B] >= 1)
        return L_FLEX2;

    return NONE;
}

template <bool Forbid>
void fillPattern4LUT(Pattern4Score p4Score[PCODE_NB])
{
    for (int i = 0; i < PATTERN_NB; i++)
        for (int j = 0; j < PATTERN_NB; j++)
            for (int m = 0; m < PATTERN_NB; m++)
                for (int n = 0; n < PATTERN_NB; n++) {
                    PatternCode pcode = PatternConfig::PCODE[i][j][m][n];
                    p4Score[pcode] =
                        getPattern4<Forbid>((Pattern)i, (Pattern)j, (Pattern)m, (Pattern)n);
                }
}

void fillPatternCodeLUT(PatternCode pcode[PATTERN_NB][PATTERN_NB][PATTERN_NB][PATTERN_NB])
{
    constexpr int N     = PATTERN_NB;
    constexpr int N2    = N * N;
    constexpr int N3    = N2 * N;
    constexpr int N4    = N3 * N;
    int           v[N4] = {-1};

    for (int x = 0, i = 0; x < N; x++)
        for (int y = 0; y < N; y++)
            for (int z = 0; z < N; z++)
                for (int w = 0; w < N; w++) {
                    int a = x, b = y, c = z, d = w;
                    if (a > b)
                        std::swap(a, b);
                    if (c > d)
                        std::swap(c, d);
                    if (a > c)
                        std::swap(a, c);
                    if (b > d)
                        std::swap(b, d);
                    if (b > c)
                        std::swap(b, c);

                    v[i++] = a * N3 + b * N2 + c * N + d;
                }

    for (int i = 0; i < N4; i++)
        if (v[i] > -1)
            for (int j = i + 1; j < N4; j++)
                if (v[i] == v[j])
                    v[j] = -1;

    for (int i = 0, count = 0; i < N4; i++)
        if (v[i] > -1)
            v[i] = count++;

    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++)
            for (int m = 0; m < N; m++)
                for (int n = 0; n < N; n++) {
                    int a = i, b = j, c = m, d = n;
                    if (a > b)
                        std::swap(a, b);
                    if (c > d)
                        std::swap(c, d);
                    if (a > c)
                        std::swap(a, c);
                    if (b > d)
                        std::swap(b, d);
                    if (b > c)
                        std::swap(b, c);

                    pcode[i][j][m][n] = v[a * N3 + b * N2 + c * N + d];
                }
}

template <Rule R>
void fillDefenceLUT(uint8_t defence[KeyCnt<R>][2])
{
    const auto lookupPattern2x = [](uint32_t key) -> Pattern2x {
        if constexpr (R == Rule::FREESTYLE)
            return PatternConfig::PATTERN2x[key];
        else if constexpr (R == Rule::STANDARD)
            return PatternConfig::PATTERN2xStandard[key];
        else if constexpr (R == Rule::RENJU)
            return PatternConfig::PATTERN2xRenju[key];
    };

    for (uint32_t key = 0; key < KeyCnt<R>; key++) {
        for (Color attacker : {BLACK, WHITE}) {
            uint32_t defenceMask = 0;


            if (Pattern attackPattern = lookupPattern2x(key)[attacker]; attackPattern >= F3) {


                for (int i = 0; i < 2 * HalfLineLen<R>; i++) {
                    uint32_t moveMask = 0b11 << 2 * i;
                    if ((key & moveMask) == moveMask
                        && lookupPattern2x(key & ~moveMask)[attacker] < F3)
                        defenceMask |= 1 << i;
                }



                defenceMask = (defenceMask >> (HalfLineLen<R> - 4)) & 0xff;
            }

            defence[key][attacker] = defenceMask;
        }
    }
}

}
