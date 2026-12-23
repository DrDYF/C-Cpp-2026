#include "web/GameSessions.h"
#include "web/LocalServer.h"
#include "core/RandomHex.h"
#include <array>
#include <charconv>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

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
struct EngineAsset { int id; const wchar_t* name; };
constexpr EngineAsset engineFiles[]{
#include "EngineAssets.inc"
};
constexpr std::string_view jsonType="application/json; charset=utf-8";

std::string_view resource(int id) {
    HMODULE module=GetModuleHandleW(nullptr);
    HRSRC found=FindResourceW(module,MAKEINTRESOURCEW(id),MAKEINTRESOURCEW(10));
    if(!found) throw std::runtime_error("Missing embedded resource: "+std::to_string(id));
    const HGLOBAL loaded=LoadResource(module,found);
    const auto size=SizeofResource(module,found);
    const auto* bytes=static_cast<const char*>(loaded ? LockResource(loaded) : nullptr);
    if(!bytes || !size) throw std::runtime_error("Unreadable embedded resource: "+std::to_string(id));
    return {bytes,size};
}

std::wstring launchId() {
    const auto text=randomHex(16);
    return {text.begin(),text.end()};
}
fs::path localAppData() {
    std::array<wchar_t,32768> path{};
    const auto length=GetEnvironmentVariableW(L"LOCALAPPDATA",path.data(),static_cast<DWORD>(path.size()));
    return length>0 && length<path.size() ? fs::path(path.data()) : fs::temp_directory_path();
}

void cleanupDirectory(const fs::path& directory) noexcept {
    // 子进程刚退出时文件可能还被系统短暂占用，失败后重试几次。
    for(int attempt=0;attempt<5;++attempt) {
        std::error_code error;
        for(const auto& file:engineFiles) fs::remove(directory/file.name,error);
        fs::remove(directory,error);
        std::error_code check;
        if(!fs::exists(directory,check)) return;
        Sleep(50);
    }
}

class EnginePayload {
public:
    explicit EnginePayload(const std::wstring& id) {
        const auto base=localAppData()/L"Gomoku"/L"engine";
        dir_=base/cacheKey();
        if(validCache(dir_)) return;

        fs::create_directories(base);
        const auto temporary=base/(L".tmp-"+id);
        if(!fs::create_directory(temporary)) throw std::runtime_error("Engine staging directory already exists");
        try {
            for(const auto& file:engineFiles) {
                const auto data=resource(file.id);
                const auto path=temporary/file.name;
                const auto handle=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,
                                              FILE_ATTRIBUTE_NORMAL,nullptr);
                if(handle==INVALID_HANDLE_VALUE)
                    throw std::system_error(GetLastError(),std::system_category(),"Creating engine file "+std::to_string(file.id));
                DWORD written=0;
                const auto ok=WriteFile(handle,data.data(),static_cast<DWORD>(data.size()),&written,nullptr);
                const auto writeError=ok ? ERROR_WRITE_FAULT : GetLastError();
                CloseHandle(handle);
                if(!ok || written!=data.size())
                    throw std::system_error(writeError,std::system_category(),"Writing engine file "+std::to_string(file.id));
            }
        } catch(...) {
            cleanupDirectory(temporary);
            throw;
        }

        std::error_code error;
        if(fs::exists(dir_,error)) cleanupDirectory(dir_);
        fs::rename(temporary,dir_,error);
        if(error) {
            cleanupDirectory(temporary);
            if(!validCache(dir_)) throw fs::filesystem_error("Installing engine cache",temporary,dir_,error);
        }
    }
    EnginePayload(const EnginePayload&)=delete;
    EnginePayload& operator=(const EnginePayload&)=delete;
    const fs::path& directory() const { return dir_; }
private:
    static std::wstring cacheKey() {
        std::wstring key=L"v2";
        for(const auto& file:engineFiles) key+=L"-"+std::to_wstring(resource(file.id).size());
        return key;
    }
    static bool validCache(const fs::path& directory) {
        for(const auto& file:engineFiles) {
            std::error_code error;
            const auto path=directory/file.name;
            if(!fs::is_regular_file(path,error) || fs::file_size(path,error)!=resource(file.id).size())
                return false;
        }
        return true;
    }
    fs::path dir_;
};

struct Startup {
    bool showStartupDialog=true;
    unsigned short port=0;
    fs::path urlFile;
};
void readOptions(int argc,char** argv,Startup& args) {
    for(int i=1;i<argc;++i) {
        const std::string_view arg=argv[i];
        if(arg=="--no-browser") args.showStartupDialog=false;
        else if(arg=="--url-file" && i+1<argc) args.urlFile=argv[++i];
        else if(arg=="--port" && i+1<argc) {
            const std::string_view text=argv[++i];
            unsigned value=0;
            const auto parsed=std::from_chars(text.data(),text.data()+text.size(),value);
            if(parsed.ec!=std::errc{} || parsed.ptr!=text.data()+text.size() || value>65535)
                throw std::runtime_error("Invalid --port value");
            args.port=static_cast<unsigned short>(value);
        } else throw std::runtime_error("Unknown or incomplete startup option");
    }
}

bool copyAddress(const std::wstring& address) {
    HWND owner=CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,0,0,nullptr,nullptr,
                               GetModuleHandleW(nullptr),nullptr);
    if(!owner) return false;
    const auto size=(address.size()+1)*sizeof(wchar_t);
    HGLOBAL data=GlobalAlloc(GMEM_MOVEABLE,size);
    bool copied=false;
    if(data) {
        if(auto* buffer=GlobalLock(data)) {
            std::memcpy(buffer,address.c_str(),size);
            GlobalUnlock(data);
            if(OpenClipboard(owner)) {
                copied=EmptyClipboard() && SetClipboardData(CF_UNICODETEXT,data)!=nullptr;
                CloseClipboard();
            }
        }
        if(!copied) GlobalFree(data);
    }
    DestroyWindow(owner);
    return copied;
}

void showGameAddress(std::string_view url) {
    const std::wstring address(url.begin(),url.end());
    const bool copied=copyAddress(address);
    const std::wstring message=
        (copied ? L"游戏地址复制好了。\n\n"
                : L"在浏览器地址栏输入下面的地址。\n\n")
        +address;
    MessageBoxW(nullptr,message.c_str(),L"打开五子棋",MB_OK|MB_ICONINFORMATION|MB_SETFOREGROUND);
}

void serve(Startup args) {
    const auto id=launchId();
    EnginePayload engine(id);
    web::GameSessions sessions(engine.directory());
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
        return {404,jsonType,u8R"({"error":"噶了。" })"};
    };
    web::runLocalServer(args.port,handle,[&](std::string_view url) {
        std::cout<<url<<std::endl;
        if(!args.urlFile.empty()) {
            std::ofstream file(args.urlFile,std::ios::trunc);
            file<<url<<'\n';
            if(!file) throw std::runtime_error("Cannot write --url-file");
        }
        if(args.showStartupDialog) showGameAddress(url);
        lastRequest=Clock::now();
    },[&] {
        if(quitting || (args.showStartupDialog && Clock::now()-lastRequest>=std::chrono::minutes(4))) return false;
        sessions.tick();
        return true;
    });
}

} // namespace

int main(int argc,char** argv) {
    Startup args;
    try {
        readOptions(argc,argv,args);
        serve(args);
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';
        if(args.showStartupDialog) MessageBoxA(nullptr,error.what(),"Gomoku startup failed",MB_OK|MB_ICONERROR);
        return 1;
    } catch(...) {
        std::cerr<<"Unknown startup error\n";
        if(args.showStartupDialog) MessageBoxW(nullptr,L"Unknown startup error",L"Gomoku startup failed",MB_OK|MB_ICONERROR);
        return 1;
    }
}
