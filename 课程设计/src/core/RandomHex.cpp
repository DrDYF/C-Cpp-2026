#include "RandomHex.h"

#include <array>
#include <stdexcept>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>

std::string randomHex(std::size_t bytes) {
    std::array<unsigned char, 32> buffer{};
    if(bytes == 0 || bytes > buffer.size()) bytes = 16;
    if(BCryptGenRandom(nullptr, buffer.data(), static_cast<ULONG>(bytes),
                       BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
        throw std::runtime_error("无法生成随机数。");

    static constexpr char hex[] = "0123456789abcdef";
    std::string text;
    text.reserve(bytes * 2);
    for(std::size_t i = 0; i < bytes; ++i) {
        text.push_back(hex[buffer[i] >> 4]);
        text.push_back(hex[buffer[i] & 15]);
    }
    return text;
}
