#pragma once

#include <functional>
#include <string>
#include <string_view>

namespace web {

struct HttpReply {
    int status;
    std::string_view contentType;
    std::string body;
};

using RequestHandler = std::function<HttpReply(std::string_view method,
                                              std::string_view path,
                                              std::string_view body)>;

void runLocalServer(unsigned short port,
                    const RequestHandler& handle,
                    const std::function<void(std::string_view url)>& onReady,
                    const std::function<bool()>& tick);

}
