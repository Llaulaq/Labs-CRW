cmake_minimum_required(VERSION 3.20)
project(CMakeProjectLab7 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(UDPServer UDPServer.cpp)
add_executable(UDPClient UDPClient.cpp)
add_executable(TCPServer TCPServer.cpp)
add_executable(TCPClient TCPClient.cpp)

if (MSVC)
    target_compile_options(UDPServer PRIVATE /W4 /utf-8)
    target_compile_options(UDPClient PRIVATE /W4 /utf-8)
    target_compile_options(TCPServer PRIVATE /W4 /utf-8)
    target_compile_options(TCPClient PRIVATE /W4 /utf-8)
endif()
