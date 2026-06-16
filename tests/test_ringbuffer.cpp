#include <cassert>
#include <cstdio>
#include <thread>
#include <atomic>
#include <vector>
#include "lock_free_ringbuffer.h"

int main() {
    printf("=== Ring Buffer Tests ===\n");

    printf("Test 1: SPSCRingBuffer basic ops... ");
    quant::SPSCRingBuffer<uint64_t, 16> rb;

    for (uint64_t i = 0; i < 10; ++i) {
        assert(rb.try_push(i));
    }
    assert(rb.available_read() == 10);
    assert(rb.available_write() == 6);

    for (uint64_t i = 0; i < 10; ++i) {
        uint64_t val = 0;
        assert(rb.try_pop(val));
        assert(val == i);
    }
    assert(rb.available_read() == 0);
    printf("OK\n");

    printf("Test 2: Buffer full/empty handling... ");
    quant::SPSCRingBuffer<int, 8> rb2;
    for (int i = 0; i < 8; ++i) {
        assert(rb2.try_push(i));
    }
    assert(!rb2.try_push(100));
    assert(rb2.available_write() == 0);

    int val = 0;
    for (int i = 0; i < 8; ++i) {
        assert(rb2.try_pop(val));
        assert(val == i);
    }
    assert(!rb2.try_pop(val));
    printf("OK\n");

    printf("Test 3: Front/commit API... ");
    quant::SPSCRingBuffer<int, 16> rb3;
    rb3.try_push(42);
    int* front = rb3.front();
    assert(front != nullptr && *front == 42);
    rb3.pop_commit();
    assert(rb3.available_read() == 0);
    printf("OK\n");

    printf("Test 4: Multi-threaded SPSC... ");
    fflush(stdout);
    quant::SPSCRingBuffer<uint64_t, 1024> rb4;
    std::atomic<uint64_t> produced{0};
    std::atomic<uint64_t> consumed{0};
    const uint64_t kCount = 10000;

    std::thread producer([&]() {
        for (uint64_t i = 0; i < kCount; ++i) {
            while (!rb4.try_push(i)) {
                quant::cpu_pause();
            }
            produced++;
        }
    });

    std::thread consumer([&]() {
        uint64_t expected = 0;
        while (expected < kCount) {
            uint64_t val;
            if (rb4.try_pop(val)) {
                assert(val == expected);
                expected++;
                consumed++;
            } else {
                quant::cpu_pause();
            }
        }
    });

    producer.join();
    consumer.join();

    assert(produced.load() == kCount);
    assert(consumed.load() == kCount);
    printf("OK\n");

    printf("Test 5: LockFreeRingBuffer MPSC... ");
    fflush(stdout);
    quant::LockFreeRingBuffer<uint64_t, 1024> rb5;
    std::atomic<uint64_t> total_produced{0};
    std::atomic<uint64_t> total_consumed{0};
    const uint64_t kPerProducer = 5000;
    const int kNumProducers = 4;

    std::vector<std::thread> producers;
    for (int p = 0; p < kNumProducers; ++p) {
        producers.emplace_back([&, p]() {
            for (uint64_t i = 0; i < kPerProducer; ++i) {
                uint64_t val = static_cast<uint64_t>(p) * kPerProducer + i;
                while (!rb5.try_push(val)) {
                    quant::cpu_pause();
                }
                total_produced++;
            }
        });
    }

    std::thread consumer5([&]() {
        while (total_consumed.load() < kNumProducers * kPerProducer) {
            uint64_t val;
            if (rb5.try_pop(val)) {
                total_consumed++;
            } else {
                quant::cpu_pause();
            }
        }
    });

    for (auto& t : producers) t.join();
    consumer5.join();

    assert(total_produced.load() == kNumProducers * kPerProducer);
    assert(total_consumed.load() == kNumProducers * kPerProducer);
    printf("OK\n");

    printf("All ring buffer tests passed!\n\n");
    return 0;
}
