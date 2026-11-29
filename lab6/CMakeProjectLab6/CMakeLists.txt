cmake_minimum_required(VERSION 3.20)
project(CMakeProjectLab6 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

add_executable(CMakeProjectLab6 CMakeProjectLab6.cpp)
target_link_libraries(CMakeProjectLab6 PRIVATE Threads::Threads)

if (MSVC)
    target_compile_options(CMakeProjectLab6 PRIVATE /W4 /utf-8)
endif()
