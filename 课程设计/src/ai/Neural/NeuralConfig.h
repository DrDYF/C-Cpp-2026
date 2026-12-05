#pragma once

#include "NeuralTypes.h"
#include "NeuralUtils.h"

#include <algorithm>
#include <cmath>

constexpr uint32_t PCODE_NB = combineNumber(PATTERN_NB, 4);

struct Pattern4Score
{
    int32_t  _scoreSelf : 14;
    int32_t  _scoreOppo : 14;
    uint32_t _pattern4 : 4;

    struct ScoreProxy
    {
        Pattern4Score &v;
        bool           isOppo;

        ScoreProxy &operator=(Score score)
        {
            if (isOppo)
                v._scoreOppo = score;
            else
                v._scoreSelf = score;
            return *this;
        }
        operator Score() const { return Score(isOppo ? v._scoreOppo : v._scoreSelf); }
    };
    ScoreProxy operator[](size_t idx)
    {
        return ScoreProxy {*this, idx != 0};
    }
    Score operator[](size_t idx) const
    {
        return Score(idx != 0 ? _scoreOppo : _scoreSelf);
    }
    Score          scoreSelf() const { return (Score)_scoreSelf; }
    Score          scoreOppo() const { return (Score)_scoreOppo; }
    Pattern4Score &operator=(Pattern4 pattern4) { return _pattern4 = pattern4, *this; }
    operator Pattern4() const { return Pattern4(_pattern4); }
};
static_assert(sizeof(Pattern4Score) == sizeof(int32_t));

namespace Config {

extern float               ScalingFactor;
extern Pattern4Score       P4SCORES[PCODE_NB];
extern CandidateRange      DefaultCandidateRange;

inline Pattern4Score getP4Score(PatternCode pcode)
{
    return P4SCORES[pcode];
}

inline Value winRateToValue(float winRate)
{
    float valueF32 = ScalingFactor * ::logf(winRate / (1.0f - winRate));
    valueF32       = std::clamp<float>(valueF32, VALUE_EVAL_MIN, VALUE_EVAL_MAX);
    return Value(valueF32);
}

}
