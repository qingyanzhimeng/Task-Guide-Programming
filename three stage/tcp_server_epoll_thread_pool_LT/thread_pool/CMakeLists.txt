add_library(THREAD_POOL STATIC src/thread_pool.cpp)

target_include_directories(THREAD_POOL PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

add_subdirectory(private)

target_link_libraries(THREAD_POOL PRIVATE ADD)