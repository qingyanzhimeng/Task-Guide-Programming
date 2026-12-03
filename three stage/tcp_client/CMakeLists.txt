cmake_minimum_required(VERSION 3.16)

project(tcp_client LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory(tcp_client)
add_subdirectory(main)