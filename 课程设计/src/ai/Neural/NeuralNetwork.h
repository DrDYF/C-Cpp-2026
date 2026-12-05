#pragma once

#include "NeuralEvaluator.h"
#include "NeuralSimd.h"

#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace Evaluation::quantized {

using namespace Evaluation;

constexpr uint32_t ArchHashBase    = 0x84a071fe;
constexpr int      ShapeNum        = 442503;
constexpr int      FeatureDim      = 64;
constexpr int      PolicyDim       = 32;
constexpr int      ValueDim        = 64;
constexpr int      FeatDWConvDim   = 32;
constexpr int      PolicyPWConvDim = 16;
constexpr int      NumHeadBucket   = 1;

template <int OutSize, int InSize>
struct FCWeight
{
    int8_t  weight[OutSize * InSize];
    int32_t bias[OutSize];
};

template <int OutSize, int InSize>
struct StarBlockWeight
{
    FCWeight<OutSize * 2, InSize> value_corner_up1;
    FCWeight<OutSize * 2, InSize> value_corner_up2;
    FCWeight<OutSize, OutSize>    value_corner_down;
};

struct alignas(simd::NativeAlignment) Weight
{

    int16_t  codebook[2][65536][FeatureDim];
    uint16_t mapping_index[2][ShapeNum];
    char     __padding_to_64bytes_0[36];


    int16_t feature_dwconv_weight[9][FeatDWConvDim];
    int16_t feature_dwconv_bias[FeatDWConvDim];

    struct HeadBucket
    {

        FCWeight<PolicyDim * 2, FeatureDim> policy_pwconv_layer_l1;
        FCWeight<PolicyPWConvDim * PolicyDim + PolicyPWConvDim, PolicyDim * 2>
            policy_pwconv_layer_l2;


        StarBlockWeight<ValueDim, FeatureDim> value_corner;
        StarBlockWeight<ValueDim, FeatureDim> value_edge;
        StarBlockWeight<ValueDim, FeatureDim> value_center;
        StarBlockWeight<ValueDim, ValueDim>   value_quad;


        FCWeight<ValueDim, FeatureDim + ValueDim * 4> value_l1;
        FCWeight<ValueDim, ValueDim>                  value_l2;
        FCWeight<4, ValueDim>                         value_l3;


        float policy_output_weight[16];
        float policy_output_bias;
        char  __padding_to_64bytes_1[44];
    } buckets[NumHeadBucket];
};

class Accumulator
{
public:
    struct alignas(simd::NativeAlignment) ValueSumType
    {
        static constexpr int NGroup = 3;

        std::array<int32_t, FeatureDim> global;
        std::array<int32_t, FeatureDim> group[NGroup][NGroup];
    };

    Accumulator(int boardSize);
    ~Accumulator();


    void clear(const Weight &w);

    void move(const Weight &w, Color pieceColor, int x, int y);
    void undo() { currentVersion--; }


    std::tuple<float, float, float> evaluateValue(const Weight &w);

    void evaluatePolicy(const Weight &w, PolicyBuffer &policyBuffer);

private:
    struct ChangeNum
    {
        uint16_t inner, outer;
    };




    ValueSumType *valueSumTable;
    ChangeNum    *versionChangeNumTable;
    uint16_t     *versionInnerIndexTable;
    uint16_t     *versionOuterIndexTable;

    std::array<uint32_t, 4> *indexTable;

    std::array<int16_t, FeatureDim> *mapSum;

    std::array<int16_t, FeatDWConvDim> *mapConv;


    int    boardSize;
    int    outerBoardSize;
    int    currentVersion;
    int8_t groupIndex[32];

    void initIndexTable();
    int  getBucketIndex() { return 0; }
};

class Evaluator : public Evaluation::Evaluator
{
public:
    Evaluator(int                   boardSize,
              Rule                  rule,
              Numa::NumaNodeId      numaNodeId,
              std::filesystem::path blackWeightPath,
              std::filesystem::path whiteWeightPath);
    ~Evaluator();

    void initEmptyBoard();
    void beforeMove(const Board &board, Pos pos);
    void afterUndo(const Board &board, Pos pos);

    ValueType evaluateValue(const Board &board, AccLevel level);
    void      evaluatePolicy(const Board &board, PolicyBuffer &policyBuffer, AccLevel level);

private:
    struct MoveCache
    {
        Color  oldColor, newColor;
        int8_t x, y;

        friend bool isContraryMove(MoveCache a, MoveCache b)
        {
            bool isSameCoord = a.x == b.x && a.y == b.y;
            bool isContrary  = a.oldColor == b.newColor && a.newColor == b.oldColor;
            return isSameCoord && isContrary;
        }
    };


    void clearCache(Color side);

    void addCache(Color side, int x, int y, bool isUndo);

    Weight  *weight[2];
    std::unique_ptr<Accumulator> accumulator[2];
    std::vector<MoveCache>       moveCache[2];
};

}
