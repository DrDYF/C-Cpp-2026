#pragma once
#include <filesystem>

namespace platform {
    std::filesystem::path applicationDirectory();
    void reportError(const char* message) noexcept;
}
