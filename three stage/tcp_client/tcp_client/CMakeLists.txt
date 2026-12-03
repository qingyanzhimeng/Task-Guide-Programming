add_library(TCP_CLIENT STATIC src/tcp_client.cpp)

target_include_directories(TCP_CLIENT PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

