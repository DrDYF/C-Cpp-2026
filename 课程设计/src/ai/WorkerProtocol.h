#pragma once

#include <cstdint>

namespace ai::worker {

constexpr uint32_t Magic = 0x314B4D47; // "GMK1"
constexpr uint16_t Version = 1;

enum class Command : uint8_t {
    Start = 1,
    Search = 2,
    Quit = 3,
};

enum class ReplyType : uint8_t {
    Ready = 1,
    Progress = 2,
    Result = 3,
    Error = 4,
};

#pragma pack(push, 1)

struct Move {
    int8_t  x;
    int8_t  y;
    uint8_t side; // 1 = black, 2 = white
};

struct Request {
    uint32_t magic;
    uint16_t version;
    Command  command;
    uint8_t  boardSize;
    uint8_t  rule;         // 0 = FREESTYLE
    uint8_t  threads;      // 1
    uint8_t  rootProgress;
    uint16_t moveCount;
    int32_t  budgetMs;
    Move     moves[225];
};

struct Reply {
    uint32_t  magic;
    ReplyType type;
    uint8_t   status;
    uint8_t   reason;
    int8_t    x;
    int8_t    y;
    int16_t   depth;
    int32_t   score;
    int32_t   provenPlies;
    int64_t   nodes;
    int64_t   elapsedMs;
    char      error[96];
};

#pragma pack(pop)

static_assert(sizeof(Move) == 3);
static_assert(sizeof(Request) == 692);
static_assert(sizeof(Reply) == 131);

} // namespace ai::worker
