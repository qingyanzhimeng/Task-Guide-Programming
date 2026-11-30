cmake_minimum_required(VERSION 3.16)

project(tcp_server_select_thread_pool LANGUAGES CXX)

add_executable(tcp_server
main.cpp
tcp_server.cpp
thread_pool.cpp
)

target_compile_features(tcp_server
PRIVATE cxx_std_17
)

find_package(Threads REQUIRED)

target_link_libraries(tcp_server
PRIVATE Threads::Threads
)