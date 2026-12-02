#include "ui/App.h"
#include "ui/Platform.h"
#include <charconv>
#include <cstdio>
#include <exception>
#include <limits>
#include <memory>
#include <string_view>

int main(int argc, char** argv) {
    int seconds=App::DefaultThinkSeconds;
    bool valid=argc==1;
    if(argc==3 && std::string_view(argv[1])=="--think-seconds") {
        const std::string_view value(argv[2]);
        const auto parsed=std::from_chars(value.data(),value.data()+value.size(),seconds);
        valid=parsed.ec==std::errc{} && parsed.ptr==value.data()+value.size() &&
              seconds>0 && seconds<=std::numeric_limits<int>::max()/1000;
    }
    if(!valid) {
        std::fprintf(stderr,"用法：gobang [--think-seconds 正整数]\n");
        return 2;
    }
    try {
        auto app=std::make_unique<App>(seconds*1000);
        app->run();
        return 0;
    } catch(const std::exception& error) {
        platform::reportError(error.what());
        return 1;
    }
}
