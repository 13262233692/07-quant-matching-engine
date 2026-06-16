#include <cstdio>
#include <chrono>
#include <vector>
#include <cstdlib>
#include "memory_pool.h"

constexpr int kIterations = 1000000;

int main() {
    printf("=== Memory Pool Benchmark ===\n\n");

    quant::MemoryPool<quant::Order, 65536> pool;
    std::vector<quant::Order*> ptrs;
    ptrs.reserve(kIterations);

    printf("1. Allocation throughput:\n");
    auto start = std::chrono::high_resolution_clock::now();

    for (int i = 0; i < kIterations; ++i) {
        quant::Order* p = pool.allocate();
        if (p) {
            p->order_id = i;
            ptrs.push_back(p);
        }
    }

    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    double ns_per_op = static_cast<double>(duration) / kIterations;
    double ops_per_sec = 1e9 / ns_per_op;

    printf("   Allocated %d orders in %.3f ms\n", kIterations, duration / 1e6);
    printf("   %.2f ns per allocation\n", ns_per_op);
    printf("   %.2f million ops/sec\n\n", ops_per_sec / 1e6);

    printf("2. Deallocation throughput:\n");
    start = std::chrono::high_resolution_clock::now();

    for (auto* p : ptrs) {
        pool.deallocate(p);
    }

    end = std::chrono::high_resolution_clock::now();
    duration = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    ns_per_op = static_cast<double>(duration) / kIterations;
    ops_per_sec = 1e9 / ns_per_op;

    printf("   Deallocated %d orders in %.3f ms\n", kIterations, duration / 1e6);
    printf("   %.2f ns per deallocation\n", ns_per_op);
    printf("   %.2f million ops/sec\n\n", ops_per_sec / 1e6);

    printf("3. Mixed allocation/deallocation:\n");
    ptrs.clear();
    start = std::chrono::high_resolution_clock::now();

    for (int i = 0; i < kIterations; ++i) {
        if (i % 2 == 0 || ptrs.empty()) {
            quant::Order* p = pool.allocate();
            if (p) ptrs.push_back(p);
        } else {
            size_t idx = std::rand() % ptrs.size();
            pool.deallocate(ptrs[idx]);
            ptrs[idx] = ptrs.back();
            ptrs.pop_back();
        }
    }

    end = std::chrono::high_resolution_clock::now();
    duration = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    ns_per_op = static_cast<double>(duration) / kIterations;
    ops_per_sec = 1e9 / ns_per_op;

    printf("   %d mixed operations in %.3f ms\n", kIterations, duration / 1e6);
    printf("   %.2f ns per operation\n", ns_per_op);
    printf("   %.2f million ops/sec\n\n", ops_per_sec / 1e6);

    printf("Benchmark complete.\n");
    return 0;
}
