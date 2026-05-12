cmake_minimum_required(VERSION 3.10)

project(demo)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# 设置调试模式（必须在 add_subdirectory 之前）
set(CMAKE_BUILD_TYPE Debug)

add_subdirectory(src)