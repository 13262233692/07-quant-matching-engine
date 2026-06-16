add_executable(test_mempool test_mempool.cpp)
target_link_libraries(test_mempool mempool)
add_test(NAME test_mempool COMMAND test_mempool)

add_executable(test_ringbuffer test_ringbuffer.cpp)
target_link_libraries(test_ringbuffer ringbuffer)
add_test(NAME test_ringbuffer COMMAND test_ringbuffer)

add_executable(test_fix_codec test_fix_codec.cpp)
target_link_libraries(test_fix_codec fix_codec)
add_test(NAME test_fix_codec COMMAND test_fix_codec)

add_executable(test_orderbook test_orderbook.cpp)
target_link_libraries(test_orderbook orderbook mempool)
add_test(NAME test_orderbook COMMAND test_orderbook)

add_executable(test_matching test_matching.cpp)
target_link_libraries(test_matching matching orderbook mempool ringbuffer)
add_test(NAME test_matching COMMAND test_matching)
