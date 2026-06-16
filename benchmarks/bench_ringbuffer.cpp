#include <cstdio>
#include <chrono>
#include <thread>
#include <atomic>
#include <vector>
#include "lock_free_ringbuffer.h"

constexpr int kIterations = 5000000;

int main() {
    printf("=== Ring Buffer Benchmark ===\n\n");

    printf("1. SPSCRingBuffer single-thread latency:\n");
    quant::SPSCRingBuffer<uint64_t, 65536> rb;
    uint64_t sum = 0;

    auto start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < kIterations; ++i) {
        rb.try_push(static_cast<uint64_t>(i));
        uint64_t val;
        rb.try_pop(val);
        sum += val;
    }
    auto end = std::chrono::high_resolution_clock::now();

    auto duration = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    double ns_per_op = static_cast<double>(duration) / kIterations;
    double ops_per_sec = 1e9 / ns_per_op;

    printf("   %d round-trip operations in %.3f ms\n", kIterations, duration / 1e6);
    printf("   %.2f ns per round-trip\n", ns_per_op);
    printf("   %.2f million ops/sec\n\n", ops_per_sec / 1e6);

    printf("2. SPSCRingBuffer throughput (multi-threaded):\n");
    quant::SPSCRingBuffer<uint64_t, 65536> rb2;
    std::atomic<bool> running{true};
    std::atomic<uint64_t> produced{0};
    std::atomic<uint64_t> consumed{0};

    start = std::chrono::high_resolution_clock::now();

    std::thread producer([&]() {
        for (uint64_t i = 0; i < kIterations; ++i) {
            while (!rb2.try_push(i)) {
                quant::cpu_pause();
            }
            produced++;
        }
    });

    std::thread consumer([&]() {
        uint64_t expected = 0;
        while (expected < kIterations) {
            uint64_t val;
            if (rb2.try_pop(val)) {
                expected++;
                consumed++;
            } else {
                quant::cpu_pause();
            }
        }
    });

    producer.join();
    consumer.join();

    end = std::chrono::high_resolution_clock::now();
    duration = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    ns_per_op = static_cast<double>(duration) / kIterations;
    ops_per_sec = 1e9 / ns_per_op;

    printf("   %d messages passed in %.3f ms\n", kIterations, duration / 1e6);
    printf("   %.2f ns per message\n", ns_per_op);
    printf("   %.2f million messages/sec\n\n", ops_per_sec / 1e6);

    printf("3. SPSCRingBuffer burst throughput:\n");
    quant::SPSCRingBuffer<uint64_t, 65536> rb3;
    const int kBurstSize = 1024;
    const int kNumBursts = kIterations / kBurstSize;

    start = std::chrono::high_resolution_clock::now();
    for (int b = 0; b < kNumBursts; ++b) {
        for (int i = 0; i < kBurstSize; ++i) {
            while (!rb3.try_push(static_cast<uint64_t>(b * kBurstSize + i))) {
                quant::cpu_pause();
            }
        }
        for (int i = 0; i < kBurstSize; ++i) {
            uint64_t val;
            while (!rb3.try_pop(val)) {
                quant::cpu_pause();
            }
        }
    }
    end = std::chrono::high_resolution_clock::now();

    duration = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    ns_per_op = static_cast<double>(duration) / (kNumBursts * kBurstSize);
    ops_per_sec = 1e9 / ns_per_op;

    printf("   %d burst operations in %.3f ms\n", kNumBursts * kBurstSize, duration / 1e6);
    printf("   %.2f ns per operation\n", ns_per_op);
    printf("   %.2f million ops/sec\n\n", ops_per_sec / 1e6);

    printf("4. OrderRingBuffer latency:\n");
    quant::OrderRingBuffer<65536> orb;
    quant::OrderRequest req{};
    req.type = quant::OrderRequest::Type::NEW;
    req.data.new_order.cl_ord_id = 1;
    req.data.new_order.price = 10000;
    req.data.new_order.qty = 100;

    start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < 1000000; ++i) {
        req.data.new_order.cl_ord_id = i;
        while (!orb.push(req)) {
            quant::cpu_pause();
        }
        quant::OrderRequest req_out{};
        while (!orb.pop(req_out)) {
            quant::cpu_pause();
        }
    }
    end = std::chrono::high_resolution_clock::now();

    duration = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    ns_per_op = static_cast<double>(duration) / 1000000;

    printf("   1M order request round-trips in %.3f ms\n", duration / 1e6);
    printf("   %.2f ns per order request\n", ns_per_op);
    printf("   %.2f million orders/sec\n\n", 1e9 / ns_per_op / 1e6);

    printf("Benchmark complete.\n");
    return 0;
}
