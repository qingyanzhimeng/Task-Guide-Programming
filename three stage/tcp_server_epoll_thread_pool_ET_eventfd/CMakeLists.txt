#至少要求的cmake的最小版本
cmake_minimum_required(VERSION 3.16)
#设置项目名称以及语言要求
project(tcp_server_epoll_thread_pool_ET_eventfd LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_subdirectory(main)  
add_subdirectory(thread_pool)
add_subdirectory(tcp_server)
