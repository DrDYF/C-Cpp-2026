#pragma once

#include <filesystem>
#include <iostream>
#include <string>
#include <utility>

std::string pathToConsoleString(const std::filesystem::path &path);





struct SyncOutputStream
{
    SyncOutputStream(std::ostream &os);
    ~SyncOutputStream();

    SyncOutputStream(const SyncOutputStream &)            = delete;
    SyncOutputStream &operator=(const SyncOutputStream &) = delete;
    SyncOutputStream(SyncOutputStream &&)                 = delete;
    SyncOutputStream &operator=(SyncOutputStream &&)      = delete;

    template <typename T>
    SyncOutputStream &operator<<(T &&value)
    {
        os << std::forward<T>(value);
        return *this;
    }
    SyncOutputStream &operator<<(std::ostream &(*m)(std::ostream &))
    {
        os << m;
        return *this;
    }

    std::ostream &os;
};


[[nodiscard]] inline SyncOutputStream sync_cout()
{
    return SyncOutputStream {std::cout};
}

#define ERRORL(message) sync_cout() << "ERROR " << message << std::endl
