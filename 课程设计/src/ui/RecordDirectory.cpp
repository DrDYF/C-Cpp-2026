#include "RecordDirectory.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <vector>
#else
#include "raylib.h"
#endif

std::filesystem::path recordDirectory() {
#ifdef _WIN32
    // raylib 的目录字符串使用系统代码页，不能拿来构造 MinGW 的文件系统路径。
    std::vector<wchar_t> buffer(260);
    for (;;) {
        const DWORD size=GetModuleFileNameW(nullptr,buffer.data(),static_cast<DWORD>(buffer.size()));
        if(!size) return {};
        if(size<buffer.size())
            return std::filesystem::path(buffer.data(),buffer.data()+size).parent_path()/L"records";
        buffer.resize(buffer.size()*2);
    }
#else
    return std::filesystem::path(GetApplicationDirectory())/"records";
#endif
}
