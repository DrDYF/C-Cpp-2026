#pragma once

#include "NeuralPos.h"
#include "NeuralTypes.h"

#include <cassert>
#include <stdexcept>
#include <string>

class Board;

namespace Evaluation {



class ValueType
{
public:
    explicit ValueType(Value value) : val(value) {}
    explicit ValueType(float winLogits,
                       float lossLogits,
                       float drawLogits,
                       bool  applySoftmax = true);
    bool  hasWinLossRate() const { return winProb >= 0.0f && lossProb >= 0.0f; }
    bool  hasDrawRate() const { return drawProb >= 0.0f; }
    float win() const { return winProb; }
    float loss() const { return lossProb; }
    float draw() const { return drawProb; }
    float winLossRate() const { return winProb - lossProb; }
    float winningRate() const { return (winLossRate() + 1) * 0.5f; }
    Value value() const
    {
        assert(val != VALUE_NONE);
        return val;
    }





    ValueType valueOfDrawWinRate(float drawWinRate, float newdrawProb = 0.0f);

private:
    Value val      = VALUE_NONE;
    float winProb  = -1.0f;
    float lossProb = -1.0f;
    float drawProb = -1.0f;
};




enum AccLevel {
    ACC_LEVEL_BEST = 0,
    ACC_LEVEL_HIGH = 1,
    ACC_LEVEL_MID  = 2,
    ACC_LEVEL_LOW  = 3,
    ACC_LEVEL_MAX_NB,
};


class PolicyBuffer
{
public:
    using PolicyType                       = float;
    static constexpr PolicyType ScoreScale = 32;

    PolicyBuffer(int boardSize) : PolicyBuffer(boardSize, boardSize) {}
    PolicyBuffer(int boardWidth, int boardHeight);

    PolicyType &operator[](Pos pos) { return policy[posToIndex(pos)]; }
    PolicyType  operator[](Pos pos) const { return policy[posToIndex(pos)]; }
    PolicyType &operator()(int x, int y) { return policy[boardWidth * y + x]; }
    PolicyType  operator()(int x, int y) const { return policy[boardWidth * y + x]; }
    PolicyType &operator()(int index) { return policy[index]; }
    PolicyType  operator()(int index) const { return policy[index]; }
    void  setComputeFlag(Pos pos, bool enabled = true) { computeFlag[posToIndex(pos)] = enabled; }
    void  setComputeFlagForAllCell(const Board &board, bool enabled = true);
    void  setComputeFlagForAllEmptyCell(const Board &board, bool enabled = true);
    void  setComputeFlagForAllCandidateCell(const Board &board, bool enabled = true);
    bool  getComputeFlag(int x, int y) const { return computeFlag[boardWidth * y + x]; }
    bool  getComputeFlag(int index) const { return computeFlag[index]; }
    void  setScoreBias(Score bias) { scoreBias = bias; }
    Score score(Pos pos) const { return Score((*this)[pos] * ScoreScale) + scoreBias; }


    void applySoftmax(PolicyType temp = 1.0f);

private:
    inline size_t posToIndex(Pos pos) const
    {
        if (pos == Pos::PASS)
            return MAX_MOVES - 1;
        else {
            size_t index = boardWidth * pos.y() + pos.x();
            assert(0 <= pos.x() && pos.x() < boardWidth);
            assert(index < bufferSize);
            return index;
        }
    }

    int        boardWidth;
    int        bufferSize;
    Score      scoreBias;
    bool       computeFlag[MAX_MOVES];
    PolicyType policy[MAX_MOVES];
};





class Evaluator
{
public:



    Evaluator(int boardSize, Rule rule);
    virtual ~Evaluator() = default;


    virtual void initEmptyBoard() = 0;

    virtual void beforeMove(const Board &board, Pos pos) {};

    virtual void afterMove(const Board &board, Pos pos) {};

    virtual void beforeUndo(const Board &board, Pos pos) {};

    virtual void afterUndo(const Board &board, Pos pos) {};

    virtual void afterPass(const Board &board) {};

    virtual void afterUndoPass(const Board &board) {};




    virtual void syncWithBoard(const Board &board);


    virtual ValueType evaluateValue(const Board &board, AccLevel level = ACC_LEVEL_BEST) = 0;

    virtual void evaluatePolicy(const Board  &board,
                                PolicyBuffer &policyBuffer,
                                AccLevel      level = ACC_LEVEL_BEST) = 0;

    virtual int getNumValueAccLevel() const { return 1; }

    virtual int getNumPolicyAccLevel() const { return 1; }

    const int  boardSize;
    const Rule rule;
};


struct UnsupportedEvaluatorError : public ::std::runtime_error
{
    UnsupportedEvaluatorError(::std::string message) : ::std::runtime_error(message) {}
};


struct UnsupportedRuleError : public UnsupportedEvaluatorError
{
    const Rule rule;
    UnsupportedRuleError(Rule rule, ::std::string message = "")
        : UnsupportedEvaluatorError(message)
        , rule(rule)
    {}
};


struct UnsupportedBoardSizeError : public UnsupportedEvaluatorError
{
    const int boardSize;
    UnsupportedBoardSizeError(int boardSize, ::std::string message = "")
        : UnsupportedEvaluatorError(message)
        , boardSize(boardSize)
    {}
};


struct IncompatibleWeightFileError : public UnsupportedEvaluatorError
{
    IncompatibleWeightFileError(::std::string message = "") : UnsupportedEvaluatorError(message) {}
};

}
