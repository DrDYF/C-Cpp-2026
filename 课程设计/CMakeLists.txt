cmake_minimum_required(VERSION 3.21)
project(gobang LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# raylib 编译选项
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)

add_subdirectory(third_party/raylib)

if(MSVC)
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/utf-8>")
endif()
file(GLOB engine_sources CONFIGURE_DEPENDS src/core/*.cpp src/ai/*.cpp)
add_library(gobang_classic STATIC ${engine_sources} engines/challenger/Policy.cpp)
target_include_directories(gobang_classic PUBLIC src engines/challenger)
file(GLOB ui_sources CONFIGURE_DEPENDS src/ui/*.cpp)
add_library(gobang_ui STATIC ${ui_sources})
target_link_libraries(gobang_ui PUBLIC gobang_classic raylib)
add_executable(gobang src/main.cpp)
target_link_libraries(gobang PRIVATE gobang_ui)
add_custom_command(TARGET gobang POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts"
        "$<TARGET_FILE_DIR:gobang>/assets/fonts" VERBATIM)

# Windows 下使用 GUI 模式，不弹出控制台
if(WIN32)
    set_target_properties(gobang PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

option(BUILD_TESTING "构建课程设计的回归测试" OFF)
include(CTest)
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
    add_executable(ui_tests tools/ui_tests.cpp)
    target_link_libraries(ui_tests PRIVATE gobang_ui)
    add_dependencies(ui_tests gobang)
    add_test(NAME ui COMMAND ${CMAKE_COMMAND} "-DTEST_EXE=$<TARGET_FILE:ui_tests>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/ui_record_path_test.cmake")
    set_tests_properties(ui PROPERTIES WORKING_DIRECTORY "$<TARGET_FILE_DIR:gobang>")
endif()
