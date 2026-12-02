cmake_minimum_required(VERSION 3.21)
project(gobang LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(GOMOKU_GUI "构建五子棋图形界面" ON)
option(GOMOKU_STATIC_RUNTIME "Windows 构建静态链接编译器运行库" ON)
option(BUILD_TESTING "构建课程设计的回归测试" OFF)
include(CTest)
set(THREADS_PREFER_PTHREAD_FLAG TRUE)
find_package(Threads REQUIRED)
if(MSVC)
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/utf-8>")
    # 所有目标使用同一套运行库，避免 GUI 与静态库的 CRT 不匹配。
    if(GOMOKU_STATIC_RUNTIME)
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        set(USE_MSVC_RUNTIME_LIBRARY_DLL OFF CACHE BOOL "" FORCE)
    else()
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
        set(USE_MSVC_RUNTIME_LIBRARY_DLL ON CACHE BOOL "" FORCE)
    endif()
endif()

file(GLOB engine_sources CONFIGURE_DEPENDS src/core/*.cpp src/ai/*.cpp)
add_library(gobang_classic STATIC ${engine_sources} engines/challenger/Policy.cpp)
target_include_directories(gobang_classic PUBLIC src engines/challenger)
target_link_libraries(gobang_classic PUBLIC Threads::Threads)
if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    # 棋盘预计算表需要较多 constexpr 求值步数，保持编译期生成。
    target_compile_options(gobang_classic PRIVATE /constexpr:steps1000000)
endif()
if(MINGW AND GOMOKU_STATIC_RUNTIME)
    # 同时静态链接 winpthread，避免脱离编译器 PATH 后找不到 DLL。
    target_link_options(gobang_classic INTERFACE -static)
endif()

if(GOMOKU_GUI)
    foreach(resource third_party/raylib/CMakeLists.txt assets/fonts/Font.ttf assets/fonts/NOTICE.txt)
        if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${resource}")
            message(FATAL_ERROR "Missing source resource: ${resource}. Get the complete course design directory.")
        endif()
    endforeach()
    # 只使用仓库内的 raylib/GLFW，构建时不下载第三方源码。
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    set(PLATFORM Desktop CACHE STRING "" FORCE)
    set(USE_EXTERNAL_GLFW OFF CACHE STRING "" FORCE)
    add_subdirectory(third_party/raylib)

    file(GLOB ui_sources CONFIGURE_DEPENDS src/ui/*.cpp)
    add_library(gobang_ui STATIC ${ui_sources})
    target_link_libraries(gobang_ui PUBLIC gobang_classic raylib)
    add_executable(gobang src/main.cpp)
    target_link_libraries(gobang PRIVATE gobang_ui)

    # 即使程序无需重新链接，也要补齐被移动或删除的字体资源。
    add_custom_target(gobang_assets
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:gobang>/assets/fonts"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/Font.ttf"
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/NOTICE.txt"
            "$<TARGET_FILE_DIR:gobang>/assets/fonts" VERBATIM)
    add_dependencies(gobang gobang_assets)

    if(WIN32)
        set_target_properties(gobang PROPERTIES WIN32_EXECUTABLE TRUE)
        target_link_libraries(gobang_ui PRIVATE user32)
        if(MSVC)
            # 保留 main 的 argc/argv 和 CRT 初始化，同时使用 Windows 图形子系统。
            target_link_options(gobang PRIVATE /ENTRY:mainCRTStartup)
        endif()
    endif()
endif()

if(BUILD_TESTING)
    add_executable(classic_tests tools/challenger_tests.cpp)
    target_include_directories(classic_tests PRIVATE tools)
    target_link_libraries(classic_tests PRIVATE gobang_classic)
    add_test(NAME classic COMMAND classic_tests)
    foreach(name hash pattern engine evaluation selfplay search movegen candidate vcf record)
        add_executable(${name}_tests tools/${name}_tests.cpp)
        target_link_libraries(${name}_tests PRIVATE gobang_classic)
        add_test(NAME ${name} COMMAND ${name}_tests)
    endforeach()
    if(GOMOKU_GUI)
        add_executable(ui_tests tools/ui_tests.cpp)
        target_link_libraries(ui_tests PRIVATE gobang_ui)
        add_dependencies(ui_tests gobang)
        add_test(NAME ui COMMAND ${CMAKE_COMMAND}
            "-DTEST_EXE=$<TARGET_FILE:ui_tests>"
            "-DFONT_DIR=$<TARGET_FILE_DIR:gobang>/assets/fonts"
            "-DSTATIC_RUNTIME=${GOMOKU_STATIC_RUNTIME}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/ui_record_path_test.cmake")
        set_tests_properties(ui PROPERTIES TIMEOUT 120)
    endif()
endif()
