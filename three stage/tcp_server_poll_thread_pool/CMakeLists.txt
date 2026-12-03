#至少要求的cmake的最小版本
cmake_minimum_required(VERSION 3.16)
#设置项目名称以及语言要求
project(tcp_server_poll_thread_pool LANGUAGES CXX)

#拆解依赖
add_executable(tcp_server_main
main.cpp
)

target_compile_features(tcp_server_main
PRIVATE cxx_std_17
)

find_package(Threads REQUIRED)
#依赖库
add_library(tcp_server
STATIC tcp_server.cpp
)

target_compile_features(tcp_server
PRIVATE cxx_std_17
)

target_link_libraries(tcp_server 
PRIVATE Threads::Threads)

add_library(thread_pool 
STATIC thread_pool.cpp)

target_compile_features(thread_pool 
PRIVATE cxx_std_17)

target_link_libraries(thread_pool 
PRIVATE Threads::Threads)

target_link_libraries(tcp_server_main 
PRIVATE tcp_server thread_pool)


