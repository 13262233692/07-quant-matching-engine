#include <cassert>
#include <cstdio>
#include <thread>
#include <atomic>
#include <vector>
#include "lock_free_ringbuffer.h"

int main() {
    printf("=== Ring Buffer Tests (Memory Order Fixed) ===\n");
    fflush(stdout);

    printf("Test 1: SPSCRingBuffer basic ops... ");
    fflush(stdout);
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
    fflush(stdout);

    printf("Test 2: Buffer full/empty handling... ");
    fflush(stdout);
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
    fflush(stdout);

    printf("Test 3: Front/commit API with acquire barrier... ");
    fflush(stdout);
    quant::SPSCRingBuffer<int, 16> rb3;
    rb3.try_push(42);
    int* front = rb3.front();
    assert(front != nullptr && *front == 42);
    rb3.pop_commit();
    assert(rb3.available_read() == 0);
    assert(rb3.front() == nullptr);
    printf("OK\n");
    fflush(stdout);

    printf("Test 4: Multi-threaded SPSC with sequence verification... ");
    fflush(stdout);
    {
        quant::SPSCRingBuffer<uint64_t, 1024> rb4;
        std::atomic<uint64_t> produced{0};
        std::atomic<uint64_t> consumed{0};
        std::atomic<bool> seq_error{false};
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
                    if (val != expected) {
                        seq_error.store(true);
                    }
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
        assert(!seq_error.load());
    }
    printf("OK\n");
    fflush(stdout);

    printf("Test 5: LockFreeRingBuffer MPSC with no-dirty-read guarantee... ");
    fflush(stdout);
    {
        quant::LockFreeRingBuffer<uint64_t, 1024> rb5;
        std::atomic<uint64_t> total_produced{0};
        std::atomic<uint64_t> total_consumed{0};
        std::atomic<bool> data_corruption{false};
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
            std::vector<bool> seen(kNumProducers * kPerProducer, false);
            while (total_consumed.load() < kNumProducers * kPerProducer) {
                uint64_t val;
                if (rb5.try_pop(val)) {
                    if (val >= kNumProducers * kPerProducer) {
                        data_corruption.store(true);
                    } else if (seen[val]) {
                        data_corruption.store(true);
                    } else {
                        seen[val] = true;
                    }
                    total_consumed++;
                } else {
                    if (total_produced.load() >= kNumProducers * kPerProducer) {
                        bool ok = rb5.try_pop(val);
                        if (!ok) break;
                        if (val >= kNumProducers * kPerProducer || seen[val]) {
                            data_corruption.store(true);
                        } else {
                            seen[val] = true;
                        }
                        total_consumed++;
                    } else {
                        quant::cpu_pause();
                    }
                }
            }
        });

        for (auto& t : producers) t.join();
        consumer5.join();

        assert(total_produced.load() == kNumProducers * kPerProducer);
        assert(total_consumed.load() == kNumProducers * kPerProducer);
        assert(!data_corruption.load());
    }
    printf("OK\n");
    fflush(stdout);

    printf("Test 6: SPSCRingBuffer OrderRequest with memory order stress... ");
    fflush(stdout);
    {
        quant::SPSCRingBuffer<quant::OrderRequest, 256> rb6;
        const int kOrderCount = 5000;
        std::atomic<int> corrupt_count{0};

        std::thread prod6([&]() {
            for (int i = 0; i < kOrderCount; ++i) {
                quant::OrderRequest req{};
                req.type = quant::OrderRequest::Type::NEW;
                req.data.new_order.cl_ord_id = static_cast<quant::ClOrdID>(i);
                req.data.new_order.symbol = 0;
                req.data.new_order.price = 10000 + i;
                req.data.new_order.qty = 100 + i;
                req.data.new_order.side = (i % 2 == 0) ? quant::OrderSide::BUY : quant::OrderSide::SELL;
                req.data.new_order.ord_type = quant::OrderType::LIMIT;
                req.arrival_time = static_cast<quant::Timestamp>(i);

                while (!rb6.try_push(req)) {
                    quant::cpu_pause();
                }
            }
        });

        std::thread cons6([&]() {
            for (int i = 0; i < kOrderCount; ++i) {
                quant::OrderRequest req{};
                while (!rb6.try_pop(req)) {
                    quant::cpu_pause();
                }

                if (req.type != quant::OrderRequest::Type::NEW ||
                    req.data.new_order.cl_ord_id != static_cast<quant::ClOrdID>(i) ||
                    req.data.new_order.price != 10000 + i ||
                    req.data.new_order.qty != static_cast<quant::Quantity>(100 + i) ||
                    req.data.new_order.side != ((i % 2 == 0) ? quant::OrderSide::BUY : quant::OrderSide::SELL)) {
                    corrupt_count++;
                }
            }
        });

        prod6.join();
        cons6.join();
        assert(corrupt_count.load() == 0);
    }
    printf("OK\n");
    fflush(stdout);

    printf("\nAll ring buffer tests passed!\n\n");
    fflush(stdout);
    return 0;
}
