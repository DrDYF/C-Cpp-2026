#include "Zobrist.h"
#include <random>
#include <mutex>

std::array<std::array<uint64_t, 3>, 225> Zobrist::table_;

void Zobrist::init() {
    static std::once_flag once;
    std::call_once(once, [] {
        std::mt19937_64 rng(20261028);
        for (auto& square : table_) for (auto& value : square) value = rng();
    });
}


uint64_t Zobrist::getValue(int x, int y, Stone color) {
    init();
    int index = y * BoardConst::SIZE + x;
    return table_[index][static_cast<int>(color)];
}
