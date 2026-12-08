cmake_minimum_required(VERSION 3.20)
project(CMakeProjectLabX LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

add_executable(CMakeProjectLabX CMakeProjectLabX.cpp)
target_link_libraries(CMakeProjectLabX PRIVATE Threads::Threads)

if (WIN32)
    target_link_libraries(CMakeProjectLabX PRIVATE Psapi)
endif()

if (MSVC)
    target_compile_options(CMakeProjectLabX PRIVATE /W4 /utf-8)
endif()
