#include "Platform.h"
#include <cstdint>
#include <cstdio>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#elif !defined(__linux__)
#include "raylib.h"
#endif

namespace platform {
std::filesystem::path applicationDirectory() {
#ifdef _WIN32
    // 保留 Windows 原生宽字符路径，避免系统代码页无法表示安装目录。
    std::vector<wchar_t> buffer(260);
    for (;;) {
        const DWORD size=GetModuleFileNameW(nullptr,buffer.data(),static_cast<DWORD>(buffer.size()));
        if(!size) return {};
        if(size<buffer.size())
            return std::filesystem::path(buffer.data(),buffer.data()+size).parent_path();
        if(buffer.size()>=32768) return {};
        buffer.resize(32768);
    }
#elif defined(__APPLE__)
    std::uint32_t size=1024;
    std::vector<char> buffer(size);
    if(_NSGetExecutablePath(buffer.data(),&size)!=0) {
        buffer.resize(size);
        if(_NSGetExecutablePath(buffer.data(),&size)!=0) return {};
    }
    const std::filesystem::path executable(buffer.data());
    std::error_code error;
    const auto resolved=std::filesystem::canonical(executable,error);
    return error ? executable.parent_path() : resolved.parent_path();
#elif defined(__linux__)
    std::error_code error;
    const auto executable=std::filesystem::read_symlink("/proc/self/exe",error);
    return error ? std::filesystem::path{} : executable.parent_path();
#else
    return std::filesystem::path(GetApplicationDirectory());
#endif
}

void reportError(const char* message) noexcept {
    std::fprintf(stderr,"Gomoku: %s\n",message);
#ifdef _WIN32
    // GUI 子系统没有可见控制台，启动错误必须让用户看得到。
    wchar_t text[1024]{};
    if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,message,-1,text,1024)>0)
        MessageBoxW(nullptr,text,L"五子棋运行失败",MB_OK|MB_ICONERROR);
    else
        MessageBoxW(nullptr,L"程序运行失败，请检查构建环境和字体资源。",L"五子棋",MB_OK|MB_ICONERROR);
#endif
}
}
