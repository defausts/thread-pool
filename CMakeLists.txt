cmake_minimum_required(VERSION 3.10)
project(thread-pool)

enable_testing()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

# 创建库
add_library(thread_pool src/thread_pool.cpp)
target_include_directories(thread_pool PUBLIC include)
target_link_libraries(thread_pool PUBLIC Threads::Threads)

# 测试
add_executable(tests tests/thread_pool_tests.cpp)
target_link_libraries(tests PRIVATE thread_pool)
add_test(NAME thread_pool_tests COMMAND tests)
