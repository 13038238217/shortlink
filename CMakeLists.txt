cmake_minimum_required(VERSION 3.14)

project(shortlink VERSION 1.0.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()

if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(CMAKE_CXX_FLAGS_DEBUG "-g -O0 -fno-omit-frame-pointer" CACHE STRING "Debug 模式编译选项" FORCE)
    add_compile_definitions(SPDLOG_ACTIVE_LEVEL=SPDLOG_LEVEL_TRACE)
    message(STATUS "Debug 模式：已设置 CMAKE_CXX_FLAGS_DEBUG=-g -O0 -fno-omit-frame-pointer（含完整调试符号，无优化）")
else()
    add_compile_definitions(SPDLOG_ACTIVE_LEVEL=SPDLOG_LEVEL_INFO)
    message(STATUS "Release 模式：使用默认优化选项")
endif()

# ======================== 依赖管理 ========================

# spdlog — 优先查找系统安装，否则通过 FetchContent 自动下载
find_package(spdlog QUIET)
if(NOT spdlog_FOUND)
    include(FetchContent)
    FetchContent_Declare(
        spdlog
        GIT_REPOSITORY https://github.com/gabime/spdlog.git
        GIT_TAG        v1.13.0
    )
    FetchContent_MakeAvailable(spdlog)
    message(STATUS "spdlog 已通过 FetchContent 自动下载（v1.13.0）")
else()
    message(STATUS "spdlog 已从系统找到：${spdlog_DIR}")
endif()

add_subdirectory(src)