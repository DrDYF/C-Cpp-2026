#pragma once

#include "NeuralPos.h"
#include "NeuralTypes.h"

#include <stdexcept>
#include <string>

class NeuralBoard;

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
        return val == VALUE_NONE ? VALUE_DRAW : val;
    }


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


class Evaluator
{
public:

    Evaluator(int boardSize, Rule rule);
    virtual ~Evaluator() = default;


    virtual void initEmptyBoard() = 0;

    virtual void beforeMove(const NeuralBoard &board, Pos pos) {};

    virtual void afterMove(const NeuralBoard &board, Pos pos) {};

    virtual void beforeUndo(const NeuralBoard &board, Pos pos) {};

    virtual void afterUndo(const NeuralBoard &board, Pos pos) {};

    virtual void afterPass(const NeuralBoard &board) {};

    virtual void afterUndoPass(const NeuralBoard &board) {};

    virtual void syncWithBoard(const NeuralBoard &board);


    virtual ValueType evaluateValue(const NeuralBoard &board, AccLevel level = ACC_LEVEL_BEST) = 0;

    virtual int getNumValueAccLevel() const { return 1; }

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
