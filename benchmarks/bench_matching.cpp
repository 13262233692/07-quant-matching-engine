#include <cstdio>
#include <chrono>
#include <random>
#include <vector>
#include "matching_engine.h"

constexpr int kIterations = 500000;

int main() {
    printf("=== Matching Engine Benchmark ===\n\n");

    auto& engine = quant::MatchingEngine::instance();
    engine.start();

    auto* book = quant::OrderBookManager::instance().get_book(0);

    printf("1. Order matching throughput:\n");
    std::mt19937 rng(42);
    std::uniform_int_distribution<int64_t> price_dist(9900, 10100);
    std::uniform_int_distribution<uint64_t> qty_dist(10, 500);
    std::uniform_int_distribution<int> side_dist(0, 1);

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
    uint64_t total_trades = 0;

    auto start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < kIterations; ++i) {
        engine.process_request(requests[i], resp, trades);
        total_trades += trades.count;
    }
    auto end = std::chrono::high_resolution_clock::now();

    auto duration = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    double ns_per_order = static_cast<double>(duration) / kIterations;
    double orders_per_sec = 1e9 / ns_per_order;

    printf("   Processed %d orders in %.3f ms\n", kIterations, duration / 1e6);
    printf("   Generated %llu trades\n", static_cast<unsigned long long>(total_trades));
    printf("   %.2f ns per order\n", ns_per_order);
    printf("   %.2f million orders/sec\n\n", orders_per_sec / 1e6);

    printf("2. Market order matching:\n");
    quant::LimitOrderBook book2;

    for (int i = 0; i < 1000; ++i) {
        quant::Order* order = quant::OrderMemoryPool::instance().allocate();
        order->order_id = engine.next_order_id();
        order->cl_ord_id = 2000000 + i;
        order->symbol = 0;
        order->price = 10000 + (i % 100);
        order->leaves_qty = 100;
        order->cum_qty = 0;
        order->side = quant::OrderSide::SELL;
        order->type = quant::OrderType::LIMIT;
        order->status = quant::OrderStatus::NEW;
        order->timestamp = i;
        order->prev = nullptr;
        order->next = nullptr;
        order->price_level = nullptr;
        book2.add_order(order);
    }

    const int kMarketOrders = 10000;
    start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < kMarketOrders; ++i) {
        quant::OrderRequest req{};
        req.type = quant::OrderRequest::Type::NEW;
        req.data.new_order.cl_ord_id = 3000000 + i;
        req.data.new_order.symbol = 0;
        req.data.new_order.price = 0;
        req.data.new_order.qty = 10;
        req.data.new_order.side = quant::OrderSide::BUY;
        req.data.new_order.ord_type = quant::OrderType::MARKET;
        req.arrival_time = quant::current_timestamp();

        quant::OrderResponse r{};
        quant::TradeRecord t{};
        engine.process_request(req, r, t);
    }
    end = std::chrono::high_resolution_clock::now();

    duration = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    ns_per_order = static_cast<double>(duration) / kMarketOrders;
    orders_per_sec = 1e9 / ns_per_order;

    printf("   %d market orders in %.3f ms\n", kMarketOrders, duration / 1e6);
    printf("   %.2f ns per market order\n", ns_per_order);
    printf("   %.2f million market orders/sec\n\n", orders_per_sec / 1e6);

    printf("3. Order cancellation throughput:\n");
    std::vector<quant::OrderID> resting_orders;

    for (int i = 0; i < 100000; ++i) {
        quant::OrderRequest req{};
        req.type = quant::OrderRequest::Type::NEW;
        req.data.new_order.cl_ord_id = 4000000 + i;
        req.data.new_order.symbol = 0;
        req.data.new_order.price = 9000 + (i % 500);
        req.data.new_order.qty = 100;
        req.data.new_order.side = quant::OrderSide::BUY;
        req.data.new_order.ord_type = quant::OrderType::LIMIT;
        req.arrival_time = quant::current_timestamp();

        quant::OrderResponse r{};
        quant::TradeRecord t{};
        engine.process_request(req, r, t);
        if (r.status == quant::OrderStatus::NEW) {
            resting_orders.push_back(r.order_id);
        }
    }

    const int kCancels = 50000;
    start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < kCancels && i < static_cast<int>(resting_orders.size()); ++i) {
        quant::OrderRequest req{};
        req.type = quant::OrderRequest::Type::CANCEL;
        req.data.cancel.order_id = resting_orders[i];
        req.data.cancel.cl_ord_id = 5000000 + i;
        req.arrival_time = quant::current_timestamp();

        quant::OrderResponse r{};
        quant::TradeRecord t{};
        engine.process_request(req, r, t);
    }
    end = std::chrono::high_resolution_clock::now();

    duration = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    double ns_per_cancel = static_cast<double>(duration) / kCancels;

    printf("   %d cancel operations in %.3f ms\n", kCancels, duration / 1e6);
    printf("   %.2f ns per cancel\n", ns_per_cancel);
    printf("   %.2f million cancels/sec\n\n", 1e9 / ns_per_cancel / 1e6);

    printf("4. End-to-end latency (single order):\n");
    const int kLatencySamples = 10000;
    std::vector<double> latencies;
    latencies.reserve(kLatencySamples);

    for (int i = 0; i < kLatencySamples; ++i) {
        quant::OrderRequest req{};
        req.type = quant::OrderRequest::Type::NEW;
        req.data.new_order.cl_ord_id = 6000000 + i;
        req.data.new_order.symbol = 0;
        req.data.new_order.price = 8000 + i;
        req.data.new_order.qty = 10;
        req.data.new_order.side = (i % 2 == 0) ? quant::OrderSide::BUY : quant::OrderSide::SELL;
        req.data.new_order.ord_type = quant::OrderType::LIMIT;
        req.arrival_time = quant::current_timestamp();

        quant::OrderResponse r{};
        quant::TradeRecord t{};

        auto t0 = std::chrono::high_resolution_clock::now();
        engine.process_request(req, r, t);
        auto t1 = std::chrono::high_resolution_clock::now();

        double latency = std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count();
        latencies.push_back(latency);
    }

    double avg_latency = 0;
    for (double l : latencies) avg_latency += l;
    avg_latency /= latencies.size();

    std::sort(latencies.begin(), latencies.end());
    double p50 = latencies[latencies.size() / 2];
    double p99 = latencies[static_cast<size_t>(latencies.size() * 0.99)];
    double p999 = latencies[static_cast<size_t>(latencies.size() * 0.999)];

    printf("   %d samples\n", kLatencySamples);
    printf("   Average: %.2f ns (%.2f microseconds)\n", avg_latency, avg_latency / 1000);
    printf("   P50:     %.2f ns\n", p50);
    printf("   P99:     %.2f ns\n", p99);
    printf("   P99.9:   %.2f ns\n\n", p999);

    printf("Benchmark complete.\n");
    engine.stop();
    return 0;
}
