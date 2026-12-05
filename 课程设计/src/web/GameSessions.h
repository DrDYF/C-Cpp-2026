#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>

namespace web {
struct ApiReply {
    int status;
    std::string body;
};

class GameSessions {
public:
    GameSessions(std::filesystem::path workerDir,std::filesystem::path recordDir,int defaultLevel=5);
    ~GameSessions();

    void tick();
    ApiReply state(std::string_view query);
    ApiReply action(std::string_view form);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
