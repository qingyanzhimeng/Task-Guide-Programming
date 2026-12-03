add_library(TCP_SERVER STATIC src/tcp_server.cpp)

target_include_directories(TCP_SERVER PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_link_libraries(TCP_SERVER PUBLIC THREAD_POOL)