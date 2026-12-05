#include "web/GameSessions.h"
#include "web/LocalServer.h"
#include <array>
#include <charconv>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include <shellapi.h>

namespace {
namespace fs=std::filesystem;
using Clock=std::chrono::steady_clock;

struct Asset {
    int id;
    std::string_view name,type;
};
constexpr Asset webAssets[]{
    {101,"","text/html; charset=utf-8"},
    {102,"ui.css","text/css; charset=utf-8"},
    {103,"app.js","text/javascript; charset=utf-8"},
    {104,"board.js","text/javascript; charset=utf-8"},
    {105,"stars.js","text/javascript; charset=utf-8"},
    {106,"favicon.svg","image/svg+xml"},
    {107,"sky-streaks.js","text/javascript; charset=utf-8"},
    {108,"Font.ttf","font/ttf"}
};
constexpr const wchar_t* engineFiles[]{
    L"gobang_search_worker.exe",
    L"gomoku_neural_backend.dll",
    L"value-network.bin"
};
constexpr std::string_view jsonType="application/json; charset=utf-8";

std::string_view resource(int id) {
    HMODULE module=GetModuleHandleW(nullptr);
    HRSRC found=FindResourceW(module,MAKEINTRESOURCEW(id),MAKEINTRESOURCEW(10));
    if(!found) throw std::runtime_error(u8"可执行文件缺少内嵌资源，请重新构建。");
    const HGLOBAL loaded=LoadResource(module,found);
    const auto size=SizeofResource(module,found);
    const auto* bytes=static_cast<const char*>(loaded ? LockResource(loaded) : nullptr);
    if(!bytes || !size) throw std::runtime_error(u8"无法读取内嵌资源。");
    return {bytes,size};
}

std::wstring launchId() {
    std::array<unsigned char,16> bytes{};
    if(BCryptGenRandom(nullptr,bytes.data(),static_cast<ULONG>(bytes.size()),
                       BCRYPT_USE_SYSTEM_PREFERRED_RNG)!=0)
        throw std::runtime_error(u8"无法创建本次启动编号。");
    std::wstring id;
    constexpr wchar_t hex[]=L"0123456789abcdef";
    for(const auto v:bytes) {
        id.push_back(hex[v>>4]);
        id.push_back(hex[v&15]);
    }
    return id;
}

class EnginePayload {
public:
    explicit EnginePayload(const std::wstring& id) : dir_(fs::temp_directory_path()/(L"gobang-"+id)) {
        if(!fs::create_directory(dir_)) throw std::runtime_error(u8"临时引擎目录已存在。");
        try {
            for(int i=0;i<3;++i) {
                const auto data=resource(201+i);
                const auto path=dir_/engineFiles[i];
                const auto handle=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,
                                              FILE_ATTRIBUTE_NORMAL,nullptr);
                if(handle==INVALID_HANDLE_VALUE) throw std::runtime_error(u8"无法解出内嵌引擎。");
                DWORD written=0;
                const auto ok=WriteFile(handle,data.data(),static_cast<DWORD>(data.size()),&written,nullptr);
                CloseHandle(handle);
                if(!ok || written!=data.size()) throw std::runtime_error(u8"内嵌引擎写入不完整。");
            }
        } catch(...) {
            cleanup();
            throw;
        }
    }
    ~EnginePayload() { cleanup(); }
    EnginePayload(const EnginePayload&)=delete;
    EnginePayload& operator=(const EnginePayload&)=delete;
    const fs::path& directory() const { return dir_; }
private:
    void cleanup() noexcept {

        std::error_code error;
        for(const auto* file:engineFiles) fs::remove(dir_/file,error);
        fs::remove(dir_,error);
    }
    fs::path dir_;
};

fs::path records(const std::wstring& id) {
    std::array<wchar_t,32768> path{};
    const auto length=GetEnvironmentVariableW(L"LOCALAPPDATA",path.data(),static_cast<DWORD>(path.size()));
    const auto base=length>0 && length<path.size() ? fs::path(path.data()) : fs::temp_directory_path();
    return base/L"Gomoku"/L"records"/id;
}

struct Startup {
    bool browser=true;
    unsigned short port=0;
};
void readOptions(int argc,char** argv,Startup& args) {
    for(int i=1;i<argc;++i) {
        const std::string_view arg=argv[i];
        if(arg=="--no-browser") args.browser=false;
        else if(arg=="--port" && i+1<argc) {
            const std::string_view text=argv[++i];
            unsigned value=0;
            const auto parsed=std::from_chars(text.data(),text.data()+text.size(),value);
            if(parsed.ec!=std::errc{} || parsed.ptr!=text.data()+text.size() || value>65535)
                throw std::runtime_error(u8"端口必须是 0 到 65535。");
            args.port=static_cast<unsigned short>(value);
        } else throw std::runtime_error(u8"用法：gobang [--no-browser] [--port 0..65535]");
    }
}

void openBrowser(std::string_view url) {
    const std::wstring address(url.begin(),url.end());
    if(reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",address.c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)
        throw std::runtime_error(u8"无法打开默认浏览器。");
}

void serve(Startup args) {
    const auto id=launchId();
    EnginePayload engine(id);
    web::GameSessions sessions(engine.directory(),records(id));
    bool quitting=false;
    auto lastRequest=Clock::now();
    const auto handle=[&](std::string_view method,std::string_view path,std::string_view data) -> web::HttpReply {
        lastRequest=Clock::now();
        if(method=="GET") {
            constexpr std::string_view state="api/state";
            if(path==state || path.substr(0,state.size()+1)=="api/state?") {
                auto reply=sessions.state(path.size()==state.size() ? std::string_view{} : path.substr(state.size()+1));
                return {reply.status,jsonType,std::move(reply.body)};
            }
            for(const auto& asset:webAssets) if(path==asset.name) {
                return {200,asset.type,std::string(resource(asset.id))};
            }
        }
        if(method=="POST" && path=="api/action") {
            if(data=="action=quit") {
                quitting=true;
                return {200,jsonType,R"({"ok":true})"};
            }
            auto reply=sessions.action(data);
            return {reply.status,jsonType,std::move(reply.body)};
        }
        return {404,jsonType,u8R"({"error":"请求的页面不存在。" })"};
    };
    web::runLocalServer(args.port,handle,[&](std::string_view url) {
        std::cout<<url<<std::endl;
        if(args.browser) openBrowser(url);
    },[&] {
        if(quitting || (args.browser && Clock::now()-lastRequest>=std::chrono::minutes(4))) return false;
        sessions.tick();
        return true;
    });
}

void reportError(const char* message,bool browser) {
    std::cerr<<"Gomoku: "<<message<<'\n';
    if(!browser) return;
    wchar_t text[1024]{};
    if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,message,-1,text,1024)>0)
        MessageBoxW(nullptr,text,L"五子棋运行失败",MB_OK|MB_ICONERROR);
    else
        MessageBoxW(nullptr,L"程序运行失败，请检查构建环境。",L"五子棋",MB_OK|MB_ICONERROR);
}
}

int main(int argc,char** argv) {
    Startup args;
    try {
        readOptions(argc,argv,args);
        serve(args);
        return 0;
    } catch(const std::exception& error) {
        reportError(error.what(),args.browser);
        return 1;
    }
}
