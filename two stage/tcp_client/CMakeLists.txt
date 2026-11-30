cmake_minimum_required(VERSION 3.16)

project(tcp_client LANGUAGES CXX)

add_executable(tcp_client
main.cpp
tcp_client.cpp
)

target_compile_features(tcp_client
PRIVATE cxx_std_17
)