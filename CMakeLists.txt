cmake_minimum_required(VERSION 3.25)
project(quant_matching_engine VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

if(MSVC)
    add_compile_options(
        /O2
        /arch:AVX2
        /GL
        /Gw
        /GS-
        /permissive-
        /W4
        /WX
        /wd4324
        /DNOMINMAX
        /DWIN32_LEAN_AND_MEAN
    )
    add_link_options(/LTCG /OPT:REF /OPT:ICF)
else()
    add_compile_options(
        -O2
        -march=native
        -Wall
        -Wextra
        -Wno-unused-parameter
        -Wno-unused-variable
        -Wno-unused-result
        -Wno-invalid-constexpr
        -Wno-unused-but-set-variable
        -Wno-c++11-narrowing
        -Wno-infinite-recursion
    )
endif()

include_directories(
    ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_SOURCE_DIR}/src/common
    ${PROJECT_SOURCE_DIR}/src/mempool
    ${PROJECT_SOURCE_DIR}/src/ringbuffer
    ${PROJECT_SOURCE_DIR}/src/fix
    ${PROJECT_SOURCE_DIR}/src/orderbook
    ${PROJECT_SOURCE_DIR}/src/matching
)

add_library(common STATIC src/common/network_thread.cpp)
add_library(mempool STATIC src/mempool/memory_pool.cpp)
add_library(ringbuffer STATIC src/ringbuffer/lock_free_ringbuffer.cpp)
add_library(fix_codec STATIC src/fix/fix_codec.cpp)
add_library(orderbook STATIC src/orderbook/limit_order_book.cpp)
add_library(matching STATIC src/matching/matching_engine.cpp)

add_executable(matching_engine src/main.cpp)
target_link_libraries(matching_engine common mempool ringbuffer fix_codec orderbook matching)

enable_testing()
add_subdirectory(tests)
add_subdirectory(benchmarks)
