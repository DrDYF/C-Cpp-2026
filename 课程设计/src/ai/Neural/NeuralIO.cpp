#include "NeuralIO.h"

#include <mutex>

#if defined(_WIN32)
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #define WIN32_LEAN_AND_MEAN
    #include <windows.h>
#endif

static std::mutex &getSyncIOMutex()
{


    static std::mutex *syncMutex = new std::mutex;
    return *syncMutex;
}

SyncOutputStream::SyncOutputStream(std::ostream &os) : os(os)
{
    getSyncIOMutex().lock();
}

SyncOutputStream::~SyncOutputStream()
{
    getSyncIOMutex().unlock();
}



std::string pathToConsoleString(const std::filesystem::path &path)
{
#if defined(_WIN32)
    std::wstring widePath = path.wstring();


    int nCodePage     = GetConsoleOutputCP();
    int convertResult = WideCharToMultiByte(nCodePage,
                                            0,
                                            widePath.c_str(),
                                            (int)widePath.length(),
                                            nullptr,
                                            0,
                                            0,
                                            0);

    if (convertResult > 0) {
        std::string narrowPath;
        narrowPath.resize(convertResult + 1);
        convertResult = WideCharToMultiByte(nCodePage,
                                            0,
                                            widePath.c_str(),
                                            (int)widePath.length(),
                                            narrowPath.data(),
                                            (int)narrowPath.size(),
                                            0,
                                            0);

        if (convertResult > 0)
            return narrowPath.c_str();
    }

    return {};
#else
    return path.string();
#endif
}
