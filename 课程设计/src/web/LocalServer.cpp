#include "LocalServer.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <list>
#include <optional>
#include <stdexcept>
#include <utility>

namespace web {
namespace {

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

constexpr auto TickInterval = 40ms;
constexpr auto RequestTimeout = 4s;
constexpr auto ResponseTimeout = 10s;
constexpr std::size_t MaxClients = 32;
constexpr std::size_t MaxHeader = 16 * 1024;
constexpr std::size_t MaxBody = 8 * 1024;
constexpr std::size_t MaxTarget = 4096;
constexpr std::size_t SendChunk = 64 * 1024;

[[noreturn]] void networkError(const char* what) {
    throw std::runtime_error(std::string(what) + ": " + std::to_string(WSAGetLastError()));
}

class Winsock {
public:
    Winsock() {
        WSADATA data{};
        const int result = WSAStartup(MAKEWORD(2, 2), &data);
        if (result != 0)
            throw std::runtime_error("Winsock initialization failed: " + std::to_string(result));
    }
    ~Winsock() { WSACleanup(); }
    Winsock(const Winsock&) = delete;
    Winsock& operator=(const Winsock&) = delete;
};

struct Socket {
    SOCKET value = INVALID_SOCKET;
    explicit Socket(SOCKET s) : value(s) {}
    ~Socket() { close(); }
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    Socket(Socket&& other) noexcept : value(std::exchange(other.value, INVALID_SOCKET)) {}
    void close() noexcept {
        if (value != INVALID_SOCKET) {
            closesocket(value);
            value = INVALID_SOCKET;
        }
    }
};

bool configureSocket(SOCKET socket) {
    u_long enabled = 1;
    return SetHandleInformation(reinterpret_cast<HANDLE>(socket), HANDLE_FLAG_INHERIT, 0) &&
           ioctlsocket(socket, FIONBIO, &enabled) == 0;
}

std::string makeToken() {
    std::array<unsigned char, 16> bytes{};
    if (BCryptGenRandom(nullptr, bytes.data(), static_cast<ULONG>(bytes.size()),
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
        throw std::runtime_error("Cannot create a local session token");

    static constexpr char Hex[] = "0123456789abcdef";
    std::string token;
    token.reserve(bytes.size() * 2);
    for (const auto byte : bytes) {
        token.push_back(Hex[byte >> 4]);
        token.push_back(Hex[byte & 15]);
    }
    return token;
}

char lowerAscii(char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 'a' - 'A') : c;
}

bool equalAscii(std::string_view a, std::string_view b) {
    return a.size() == b.size() &&
           std::equal(a.begin(), a.end(), b.begin(),
                      [](char lhs, char rhs) { return lowerAscii(lhs) == lowerAscii(rhs); });
}

std::string_view trim(std::string_view value) {
    while (!value.empty() && (value.front() == ' ' || value.front() == '\t'))
        value.remove_prefix(1);
    while (!value.empty() && (value.back() == ' ' || value.back() == '\t'))
        value.remove_suffix(1);
    return value;
}

bool validHeaderName(std::string_view name) {
    return !name.empty() && std::all_of(name.begin(), name.end(), [](char c) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
               (c >= '0' && c <= '9') ||
               std::string_view("!#$%&'*+-.^_`|~").find(c) != std::string_view::npos;
    });
}

HttpReply errorReply(int status, const char* message) {
    return {status, "application/json; charset=utf-8",
            std::string("{\"error\":\"") + message + "\"}"};
}

HttpReply badRequest() { return errorReply(400, u8"请求格式无效"); }

struct Request {
    std::string method;
    std::string path;
    std::size_t bodyBytes = 0;
};

struct Identity {
    std::string authority;
    std::string origin;
    std::string prefix;
};

std::optional<HttpReply> parseHead(std::string_view head, const Identity& identity,
                                   Request& request) {
    const auto firstEnd = head.find("\r\n");
    const auto line = head.substr(0, firstEnd);
    head = firstEnd == std::string_view::npos ? std::string_view{} : head.substr(firstEnd + 2);
    const auto firstSpace = line.find(' ');
    if (firstSpace == std::string_view::npos) return badRequest();
    const auto secondSpace = line.find(' ', firstSpace + 1);
    if (secondSpace == std::string_view::npos) return badRequest();

    const auto method = line.substr(0, firstSpace);
    const auto target = line.substr(firstSpace + 1, secondSpace - firstSpace - 1);
    const auto version = line.substr(secondSpace + 1);
    if (version != "HTTP/1.1" && version != "HTTP/1.0") return badRequest();
    if (target.empty() || target.front() != '/') return badRequest();
    if (target.size() > MaxTarget) return errorReply(414, u8"请求地址过长");
    for (const unsigned char ch : target)
        if (ch <= 32 || ch >= 127 || ch == '#' || ch == '\\') return badRequest();

    std::optional<std::string_view> host, origin, requestTag, contentLength, contentType;
    while (!head.empty()) {
        const auto end = head.find("\r\n");
        const auto field = head.substr(0, end);
        head = end == std::string_view::npos ? std::string_view{} : head.substr(end + 2);
        const auto colon = field.find(':');
        if (colon == std::string_view::npos) return badRequest();
        const auto name = field.substr(0, colon);
        const auto value = trim(field.substr(colon + 1));
        if (!validHeaderName(name)) return badRequest();
        for (const unsigned char ch : value)
            if ((ch < 32 && ch != '\t') || ch == 127) return badRequest();


        if (equalAscii(name, "Transfer-Encoding")) return badRequest();
        if (equalAscii(name, "Expect")) return errorReply(417, u8"不支持该请求预期");
        std::optional<std::string_view>* slot = nullptr;
        if (equalAscii(name, "Host")) slot = &host;
        else if (equalAscii(name, "Origin")) slot = &origin;
        else if (equalAscii(name, "X-Gomoku-Request")) slot = &requestTag;
        else if (equalAscii(name, "Content-Length")) slot = &contentLength;
        else if (equalAscii(name, "Content-Type")) slot = &contentType;
        if (slot) {
            if (slot->has_value()) return badRequest();
            *slot = value;
        }
    }


    // 随机路径不能替代回环主机和来源检查。
    if (!host || *host != identity.authority)
        return errorReply(403, u8"本地服务主机不匹配");
    if (target.substr(0, identity.prefix.size()) != identity.prefix)
        return errorReply(404, u8"页面不存在");
    if (origin && *origin != identity.origin)
        return errorReply(403, u8"不允许跨站请求");
    if (method != "GET" && method != "POST")
        return errorReply(405, u8"不支持该请求方法");

    std::size_t length = 0;
    if (contentLength) {
        const auto value = *contentLength;
        const auto result = std::from_chars(value.data(), value.data() + value.size(), length);
        if (result.ec == std::errc::result_out_of_range)
            return errorReply(413, u8"请求内容过大");
        if (result.ec != std::errc{} || result.ptr != value.data() + value.size())
            return badRequest();
        if (length > MaxBody) return errorReply(413, u8"请求内容过大");
    }
    if (method == "POST") {
        if (!requestTag || *requestTag != "1")
            return errorReply(403, u8"缺少本地请求标记");
        if (!contentLength) return badRequest();
        if (contentType &&
            !equalAscii(trim(contentType->substr(0, contentType->find(';'))),
                        "application/x-www-form-urlencoded"))
            return errorReply(415, u8"请求内容类型不正确");
    } else if (length != 0) {
        return badRequest();
    }

    request.method.assign(method);
    request.path.assign(target.substr(identity.prefix.size()));
    request.bodyBytes = length;
    return std::nullopt;
}

const char* statusText(int status) {
    switch (status) {
        case 200: return "OK";
        case 201: return "Created";
        case 204: return "No Content";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 409: return "Conflict";
        case 413: return "Payload Too Large";
        case 414: return "URI Too Long";
        case 415: return "Unsupported Media Type";
        case 417: return "Expectation Failed";
        case 422: return "Unprocessable Entity";
        case 429: return "Too Many Requests";
        case 431: return "Request Header Fields Too Large";
        case 500: return "Internal Server Error";
        case 503: return "Service Unavailable";
        default: return "Response";
    }
}

struct Client {
    Socket socket;
    Clock::time_point deadline = Clock::now() + RequestTimeout;
    std::string incoming;
    std::optional<Request> request;
    std::size_t bodyOffset = 0;
    std::string responseHead;
    std::string responseBody;
    std::size_t headSent = 0;
    std::size_t bodySent = 0;

    explicit Client(Socket s) : socket(std::move(s)) {}
    bool responding() const { return !responseHead.empty(); }

    void respond(HttpReply reply) {
        if (reply.status < 200 || reply.status > 599 ||
            !std::all_of(reply.contentType.begin(), reply.contentType.end(),
                         [](unsigned char c) { return c >= 32 && c < 127; }))
            reply = errorReply(500, u8"本地服务处理失败");
        if (reply.status == 204 || reply.status == 304) reply.body.clear();
        const auto type = reply.contentType.empty() ? "text/plain; charset=utf-8" : reply.contentType;
        responseHead = "HTTP/1.1 " + std::to_string(reply.status) + ' ' +
                       statusText(reply.status) + "\r\nContent-Type: ";
        responseHead.append(type);
        responseHead += "\r\nConnection: close\r\nContent-Length: " +
                        std::to_string(reply.body.size()) +
                        "\r\nCache-Control: no-store\r\n"
                        "X-Content-Type-Options: nosniff\r\n"
                        "X-Frame-Options: DENY\r\n"
                        "Referrer-Policy: no-referrer\r\n"
                        "Cross-Origin-Resource-Policy: same-origin\r\n"
                        "Content-Security-Policy: default-src 'self'; script-src 'self'; "
                        "style-src 'self'; img-src 'self'; font-src 'self'; connect-src 'self'; "
                        "frame-ancestors 'none'; object-src 'none'; base-uri 'none'; form-action 'self'\r\n";
        if (reply.status == 405) responseHead += "Allow: GET, POST\r\n";
        responseHead += "\r\n";
        responseBody = std::move(reply.body);
        incoming.clear();
        request.reset();
        deadline = Clock::now() + ResponseTimeout;
    }

    bool receive(const Identity& identity, const RequestHandler& handle) {
        char buffer[8192];
        const int n = recv(socket.value, buffer, sizeof(buffer), 0);
        if (n == SOCKET_ERROR) return WSAGetLastError() == WSAEWOULDBLOCK;
        if (n == 0) return false;
        incoming.append(buffer, static_cast<std::size_t>(n));

        if (!request) {
            const auto end = incoming.find("\r\n\r\n");
            if (end == std::string::npos) {
                if (incoming.size() >= MaxHeader)
                    respond(errorReply(431, u8"请求头过长"));
                return true;
            }
            bodyOffset = end + 4;
            if (bodyOffset > MaxHeader) {
                respond(errorReply(431, u8"请求头过长"));
                return true;
            }
            Request parsed;
            auto error = parseHead(std::string_view(incoming).substr(0, end), identity, parsed);
            if (error) {
                respond(std::move(*error));
                return true;
            }
            request = std::move(parsed);
        }

        const auto expected = bodyOffset + request->bodyBytes;
        if (incoming.size() < expected) return true;
        if (incoming.size() > expected) {
            respond(badRequest());
            return true;
        }

        try {
            respond(handle(request->method, request->path, std::string_view(incoming).substr(bodyOffset)));
        } catch (...) {
            respond(errorReply(500, u8"本地服务处理失败"));
        }
        return true;
    }

    bool sendResponse() {
        auto& message = headSent < responseHead.size() ? responseHead : responseBody;
        auto& sent = headSent < responseHead.size() ? headSent : bodySent;
        if (sent < message.size()) {
            const int size = static_cast<int>(std::min(SendChunk, message.size() - sent));
            const int n = send(socket.value, message.data() + sent, size, 0);
            if (n == SOCKET_ERROR) return WSAGetLastError() == WSAEWOULDBLOCK;
            if (n == 0) return false;
            sent += static_cast<std::size_t>(n);
        }
        if (headSent == responseHead.size() && bodySent == responseBody.size()) {
            shutdown(socket.value, SD_SEND);
            return false;
        }
        return true;
    }
};

}

void runLocalServer(unsigned short port, const RequestHandler& handle,
                    const std::function<void(std::string_view url)>& onReady,
                    const std::function<bool()>& tick) {
    if (!handle) throw std::invalid_argument("Missing local request handler");
    Winsock winsock;
    Socket listener(WSASocketW(AF_INET, SOCK_STREAM, IPPROTO_TCP, nullptr, 0,
                              WSA_FLAG_NO_HANDLE_INHERIT));
    if (listener.value == INVALID_SOCKET) networkError("Cannot create local listener");
    const int exclusive = 1;
    if (setsockopt(listener.value, SOL_SOCKET, SO_EXCLUSIVEADDRUSE,
                   reinterpret_cast<const char*>(&exclusive), sizeof(exclusive)) == SOCKET_ERROR)
        networkError("Cannot reserve local port");
    if (!configureSocket(listener.value)) networkError("Cannot configure local listener");

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons(port);
    if (bind(listener.value, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == SOCKET_ERROR)
        networkError("Cannot bind local listener");
    if (listen(listener.value, SOMAXCONN) == SOCKET_ERROR)
        networkError("Cannot listen on local port");

    int addressSize = sizeof(address);
    if (getsockname(listener.value, reinterpret_cast<sockaddr*>(&address), &addressSize) == SOCKET_ERROR)
        networkError("Cannot read local port");
    const unsigned short actualPort = ntohs(address.sin_port);
    const std::string authority = actualPort == 80 ? "127.0.0.1" :
        "127.0.0.1:" + std::to_string(actualPort);
    const Identity identity{authority, "http://" + authority, "/" + makeToken() + "/"};
    const std::string url = identity.origin + identity.prefix;
    if (onReady) onReady(url);

    std::list<Client> clients;
    auto nextTick = Clock::now();
    auto stopDeadline = Clock::time_point::max();
    bool stopping = false;

    for (;;) {
        const auto now = Clock::now();
        if (!stopping && now >= nextTick) {
            if (tick && !tick()) {
                stopping = true;
                listener.close();
                stopDeadline = Clock::now() + 250ms;
            }
            nextTick = Clock::now() + TickInterval;
        }
        clients.remove_if([&](const Client& client) {
            return now >= client.deadline || (stopping && !client.responding());
        });
        if (stopping && (clients.empty() || now >= stopDeadline)) return;


        fd_set readers, writers;
        FD_ZERO(&readers);
        FD_ZERO(&writers);
        if (!stopping) FD_SET(listener.value, &readers);
        for (const auto& client : clients) {
            if (client.responding()) FD_SET(client.socket.value, &writers);
            else FD_SET(client.socket.value, &readers);
        }
        const auto remaining = (stopping ? stopDeadline : nextTick) - Clock::now();
        const auto wait = std::clamp(std::chrono::duration_cast<std::chrono::microseconds>(remaining),
                                     0us, std::chrono::duration_cast<std::chrono::microseconds>(TickInterval));
        timeval timeout{0, static_cast<long>(wait.count())};
        const int ready = select(0, &readers, &writers, nullptr, &timeout);
        if (ready == SOCKET_ERROR) {
            if (WSAGetLastError() == WSAEINTR) continue;
            networkError("Local server polling failed");
        }
        if (ready == 0) continue;

        for (auto it = clients.begin(); it != clients.end();) {
            bool keep = true;
            if (it->responding()) {
                if (FD_ISSET(it->socket.value, &writers)) keep = it->sendResponse();
            } else if (FD_ISSET(it->socket.value, &readers)) {
                keep = it->receive(identity, handle);
            }
            if (keep) ++it;
            else it = clients.erase(it);
        }
        if (!stopping && FD_ISSET(listener.value, &readers)) {
            for (std::size_t i = 0; i < MaxClients; ++i) {
                Socket accepted(accept(listener.value, nullptr, nullptr));
                if (accepted.value == INVALID_SOCKET) break;
                if (clients.size() < MaxClients && configureSocket(accepted.value))
                    clients.emplace_back(std::move(accepted));
            }
        }
    }
}

}
