#include <cassert>
#include <cstdio>
#include <vector>
#include "memory_pool.h"

struct TestStruct {
    uint64_t a;
    uint64_t b;
    uint64_t c;
    uint64_t d;
};

int main() {
    printf("=== Memory Pool Tests ===\n");

    quant::MemoryPool<TestStruct, 4096> pool;

    printf("Test 1: Basic allocation... ");
    TestStruct* p1 = pool.allocate();
    assert(p1 != nullptr);
    p1->a = 1; p1->b = 2; p1->c = 3; p1->d = 4;
    assert(p1->a == 1 && p1->b == 2 && p1->c == 3 && p1->d == 4);
    printf("OK\n");

    printf("Test 2: Multiple allocations... ");
    std::vector<TestStruct*> ptrs;
    for (int i = 0; i < 100; ++i) {
        TestStruct* p = pool.allocate();
        assert(p != nullptr);
        p->a = i;
        ptrs.push_back(p);
    }
    for (int i = 0; i < 100; ++i) {
        assert(ptrs[i]->a == static_cast<uint64_t>(i));
    }
    printf("OK\n");

    printf("Test 3: Deallocation... ");
    for (int i = 0; i < 50; ++i) {
        pool.deallocate(ptrs[i]);
    }
    for (int i = 0; i < 50; ++i) {
        TestStruct* p = pool.allocate();
        assert(p != nullptr);
    }
    printf("OK\n");

    printf("Test 4: OrderMemoryPool... ");
    quant::Order* order = quant::OrderMemoryPool::instance().allocate();
    assert(order != nullptr);
    order->order_id = 123;
    order->price = 10000;
    order->leaves_qty = 100;
    assert(order->order_id == 123);
    assert(order->price == 10000);
    assert(order->leaves_qty == 100);
    quant::OrderMemoryPool::instance().deallocate(order);
    printf("OK\n");

    printf("All memory pool tests passed!\n\n");
    return 0;
}
