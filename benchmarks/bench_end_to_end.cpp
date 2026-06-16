#include <cstdio>
#include <chrono>
#include <thread>
#include <atomic>
#include <vector>
#include <random>
#include "fix_codec.h"
#include "lock_free_ringbuffer.h"
#include "matching_engine.h"
#include "network_thread.h"

constexpr int kIterations = 1000000;

int main() {
    printf("=== End-to-End Matching Engine Benchmark ===\n\n");

    auto& network_thread = quant::NetworkThread::instance();
    auto& matching_thread = quant::MatchingThread::instance();

    matching_thread.start();
    network_thread.start();

    printf("1. Full pipeline: FIX encode -> ringbuffer -> matching -> response\n");

    quant::fix::FIXEncoder encoder;
    std::mt19937 rng(12345);
    std::uniform_int_distribution<int64_t> price_dist(9900, 10100);
    std::uniform_int_distribution<uint64_t> qty_dist(10, 500);
    std::uniform_int_distribution<int> side_dist(0, 1);

    auto& engine = quant::MatchingEngine::instance();

    std::vector<quant::OrderRequest> requests;
    requests.reserve(kIterations);

    for (int i = 0; i < kIterations; ++i) {
        quant::OrderRequest req{};
        req.type = quant::OrderRequest::Type::NEW;
        req.data.new_order.cl_ord_id = i + 1;
        req.data.new_order.symbol = 0;
        req.data.new_order.price = price_dist(rng);
        req.data.new_order.qty = qty_dist(rng);
        req.data.new_order.side = (side_dist(rng) == 0) ? quant::OrderSide::BUY : quant::OrderSide::SELL;
        req.data.new_order.ord_type = quant::OrderType::LIMIT;
        req.arrival_time = quant::current_timestamp();
        requests.push_back(req);
    }

    quant::OrderResponse resp{};
    quant::TradeRecord trades{};

    auto start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < kIterations; ++i) {
        encoder.reset();
        encoder.finish("D");
        encoder.add(quant::fix::Tag::ClOrdID, static_cast<uint64_t>(requests[i].data.new_order.cl_ord_id));
        encoder.add(quant::fix::Tag::Symbol, "BTCUSDT");
        encoder.add(quant::fix::Tag::Side, (requests[i].data.new_order.side == quant::OrderSide::BUY) ? '1' : '2');
        encoder.add(quant::fix::Tag::OrderQty, static_cast<uint64_t>(requests[i].data.new_order.qty));
        encoder.add(quant::fix::Tag::Price, requests[i].data.new_order.price);
        encoder.add(quant::fix::Tag::OrdType, '2');
        auto encoded = encoder.finalize();

        quant::fix::FIXMessageView view;
        view.parse(encoded);

        quant::OrderRequest parsed_req{};
        quant::fix::FIXCodec::instance().decode_new_order(view, parsed_req);

        engine.process_request(parsed_req, resp, trades);
    }
    auto end = std::chrono::high_resolution_clock::now();

    auto duration = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    double ns_per_order = static_cast<double>(duration) / kIterations;
    double orders_per_sec = 1e9 / ns_per_order;

    printf("   %d full pipeline operations in %.3f ms\n", kIterations, duration / 1e6);
    printf("   Total orders processed: %llu\n", static_cast<unsigned long long>(engine.total_orders_processed()));
    printf("   Total trades executed: %llu\n", static_cast<unsigned long long>(engine.total_trades()));
    printf("   %.2f ns per order (end-to-end)\n", ns_per_order);
    printf("   %.2f million orders/sec\n\n", orders_per_sec / 1e6);

    printf("2. Multi-threaded throughput test (network -> matching):\n");
    std::atomic<bool> producer_running{true};
    std::atomic<uint64_t> producer_count{0};
    std::atomic<uint64_t> consumer_count{0};

    const int kProducerThreads = 2;
    const int kConsumerThreads = 1;

    auto& rb = quant::OrderRingBuffer<65536>::instance();

    std::vector<std::thread> producers;
    for (int t = 0; t < kProducerThreads; ++t) {
        producers.emplace_back([&, t]() {
            std::mt19937 r(t * 1000);
            std::uniform_int_distribution<int64_t> pd(9900, 10100);
            std::uniform_int_distribution<uint64_t> qd(10, 500);
            std::uniform_int_distribution<int> sd(0, 1);

            uint64_t count = 0;
            while (producer_running.load(std::memory_order_acquire)) {
                quant::OrderRequest req{};
                req.type = quant::OrderRequest::Type::NEW;
                req.data.new_order.cl_ord_id = count + t * 1000000;
                req.data.new_order.symbol = 0;
                req.data.new_order.price = pd(r);
                req.data.new_order.qty = qd(r);
                req.data.new_order.side = (sd(r) == 0) ? quant::OrderSide::BUY : quant::OrderSide::SELL;
                req.data.new_order.ord_type = quant::OrderType::LIMIT;
                req.arrival_time = quant::current_timestamp();

                while (!rb.push(req)) {
                    quant::cpu_pause();
                }
                count++;
                producer_count.fetch_add(1, std::memory_order_acq_rel);

                if (count % 100000 == 0) {
                    std::this_thread::sleep_for(std::chrono::microseconds(10));
                }
            }
        });
    }

    std::vector<std::thread> consumers;
    for (int t = 0; t < kConsumerThreads; ++t) {
        consumers.emplace_back([&]() {
            quant::OrderResponse r{};
            quant::TradeRecord tr{};
            while (producer_running.load(std::memory_order_acquire) || rb.buffer().available_read() > 0) {
                quant::OrderRequest req{};
                if (rb.pop(req)) {
                    engine.process_request(req, r, tr);
                    consumer_count.fetch_add(1, std::memory_order_acq_rel);
                } else {
                    quant::cpu_pause();
                }
            }
        });
    }

    int test_duration_seconds = 5;
    printf("   Running for %d seconds...\n", test_duration_seconds);

    auto t_start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < test_duration_seconds; ++i) {
        auto cur_prod = producer_count.load();
        auto cur_cons = consumer_count.load();
        printf("\r   Producer: %llu, Consumer: %llu, Queue: %zu",
               static_cast<unsigned long long>(cur_prod),
               static_cast<unsigned long long>(cur_cons),
               rb.buffer().available_read());
        fflush(stdout);
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
    printf("\n");

    producer_running.store(false, std::memory_order_release);

    for (auto& t : producers) t.join();
    for (auto& t : consumers) t.join();

    auto t_end = std::chrono::high_resolution_clock::now();
    auto test_duration = std::chrono::duration_cast<std::chrono::milliseconds>(t_end - t_start).count();

    uint64_t total_consumed = consumer_count.load();
    double throughput = static_cast<double>(total_consumed) / (test_duration / 1000.0);

    printf("   Test completed in %.2f seconds\n", test_duration / 1000.0);
    printf("   Total consumed: %llu orders\n", static_cast<unsigned long long>(total_consumed));
    printf("   Throughput: %.2f orders/sec\n", throughput);
    printf("   Throughput: %.2f million orders/sec\n\n", throughput / 1e6);

    printf("3. Latency distribution under load:\n");
    const int kLatencySamples = 10000;
    std::vector<double> latencies;
    latencies.reserve(kLatencySamples);

    for (int i = 0; i < kLatencySamples; ++i) {
        quant::OrderRequest req{};
        req.type = quant::OrderRequest::Type::NEW;
        req.data.new_order.cl_ord_id = 20000000 + i;
        req.data.new_order.symbol = 0;
        req.data.new_order.price = 5000 + i;
        req.data.new_order.qty = 10;
        req.data.new_order.side = (i % 2 == 0) ? quant::OrderSide::BUY : quant::OrderSide::SELL;
        req.data.new_order.ord_type = quant::OrderType::LIMIT;
        req.arrival_time = quant::current_timestamp();

        quant::OrderResponse r{};
        quant::TradeRecord t{};

        auto t0 = std::chrono::high_resolution_clock::now();
        while (!rb.push(req)) { quant::cpu_pause(); }
        while (true) {
            quant::OrderRequest check_req{};
            if (rb.buffer().available_read() == 0) break;
            if (rb.pop(check_req)) {
                engine.process_request(check_req, r, t);
                break;
            }
            quant::cpu_pause();
        }
        auto t1 = std::chrono::high_resolution_clock::now();

        double latency = std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count();
        latencies.push_back(latency);
    }

    std::sort(latencies.begin(), latencies.end());
    double avg = 0;
    for (double l : latencies) avg += l;
    avg /= latencies.size();

    printf("   %d samples\n", kLatencySamples);
    printf("   Average:  %.2f ns (%.2f us)\n", avg, avg / 1000);
    printf("   P50:      %.2f ns\n", latencies[latencies.size() / 2]);
    printf("   P90:      %.2f ns\n", latencies[static_cast<size_t>(latencies.size() * 0.9)]);
    printf("   P99:      %.2f ns\n", latencies[static_cast<size_t>(latencies.size() * 0.99)]);
    printf("   P99.9:    %.2f ns\n", latencies[static_cast<size_t>(latencies.size() * 0.999)]);
    printf("   P99.99:   %.2f ns\n\n", latencies[static_cast<size_t>(latencies.size() * 0.9999)]);

    network_thread.stop();
    matching_thread.stop();

    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    printf("Final Stats:\n");
    printf("  Total Orders Processed: %llu\n", static_cast<unsigned long long>(engine.total_orders_processed()));
    printf("  Total Trades Executed: %llu\n", static_cast<unsigned long long>(engine.total_trades()));
    printf("\nBenchmark complete.\n");
    return 0;
}
