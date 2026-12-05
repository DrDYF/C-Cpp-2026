cmake_minimum_required(VERSION 3.21)
project(gobang LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(GOMOKU_GUI "构建五子棋浏览器界面" ON)
option(GOMOKU_STATIC_RUNTIME "Windows 构建静态链接编译器运行库" ON)
set(THREADS_PREFER_PTHREAD_FLAG TRUE)
find_package(Threads REQUIRED)
if(MSVC)
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/utf-8>")

    if(GOMOKU_STATIC_RUNTIME)
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    else()
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
    endif()
endif()

set(tactics_sources)
foreach(name IN ITEMS MoveGen ThreatSearch VCFSearch)
    set(source "src/ai/ATK&DEF/${name}.cpp")
    if(WIN32 AND CMAKE_GENERATOR MATCHES "^Ninja")
        # 保留源码目录名，避免 cmd 拆开含 & 的对象路径。
        set(source "${CMAKE_CURRENT_BINARY_DIR}/atk-def/${name}.cpp")
        file(GENERATE OUTPUT "${source}" CONTENT "#include \"ai/ATK&DEF/${name}.cpp\"\n")
    endif()
    list(APPEND tactics_sources "${source}")
endforeach()

set(engine_sources
    src/ai/Search/AIEngine.cpp
    src/ai/Search/ChallengerPolicy.cpp
    src/ai/Evaluator/Evaluator.cpp
    src/ai/Evaluator/Pattern.cpp
    src/ai/Search/Search.cpp
    src/ai/Search/TranspositionTable.cpp
    ${tactics_sources}
    src/core/Board.cpp
    src/core/GameRecord.cpp
    src/core/Zobrist.cpp)
add_library(gobang_classic STATIC ${engine_sources})
target_include_directories(gobang_classic PUBLIC src)
target_link_libraries(gobang_classic PUBLIC Threads::Threads)
if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")

    target_compile_options(gobang_classic PRIVATE /constexpr:steps1000000)
endif()
if(MINGW AND GOMOKU_STATIC_RUNTIME)

    target_link_options(gobang_classic INTERFACE -static)
endif()

if(GOMOKU_GUI)
    if(NOT WIN32 OR NOT MINGW OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "The Neural backend requires Windows x64 MinGW.")
    endif()
    if(CMAKE_CONFIGURATION_TYPES)
        set(worker_output_dir "${PROJECT_BINARY_DIR}/$<CONFIG>/neural-defense")
    else()
        set(worker_output_dir "${PROJECT_BINARY_DIR}/neural-defense")
    endif()


    add_library(gomoku_neural_backend SHARED
        src/ai/Evaluator/NeuralBridge.cpp
        src/ai/Neural/NeuralBoard.cpp
        src/ai/Neural/NeuralPattern.cpp
        src/ai/Neural/NeuralNetwork.cpp
        src/ai/Neural/NeuralIO.cpp
        src/ai/Neural/NeuralPlatform.cpp)
    set_target_properties(gomoku_neural_backend PROPERTIES
        PREFIX "" WINDOWS_EXPORT_ALL_SYMBOLS OFF RUNTIME_OUTPUT_DIRECTORY "${worker_output_dir}")
    target_include_directories(gomoku_neural_backend PRIVATE third_party/simde/include)
    target_compile_definitions(gomoku_neural_backend PRIVATE USE_SSE GOMOKU_NEURAL_EXPORT)
    target_compile_options(gomoku_neural_backend PRIVATE -mssse3 -msse4.1)
    target_link_libraries(gomoku_neural_backend PRIVATE Threads::Threads)

    # 神经估值和进度宏会改变搜索类型布局，不能复用经典库。
    add_executable(gobang_search_worker src/ai/SearchWorker.cpp ${engine_sources})
    set_target_properties(gobang_search_worker PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${worker_output_dir}")
    target_include_directories(gobang_search_worker PRIVATE src)
    target_compile_definitions(gobang_search_worker PRIVATE GOMOKU_NEURAL_VALUE GOMOKU_UI_ROOT_PROGRESS)
    target_link_libraries(gobang_search_worker PRIVATE gomoku_neural_backend Threads::Threads)
    if(GOMOKU_STATIC_RUNTIME)
        target_link_options(gomoku_neural_backend PRIVATE -static)
        target_link_options(gobang_search_worker PRIVATE -static)
    endif()
    add_subdirectory(src/web)
endif()

