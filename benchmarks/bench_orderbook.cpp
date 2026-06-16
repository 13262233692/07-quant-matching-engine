#include <cstdio>
#include <chrono>
#include <random>
#include <vector>
#include "limit_order_book.h"

constexpr int kIterations = 1000000;

int main() {
    printf("=== Order Book Benchmark ===\n\n");

    quant::LimitOrderBook book;
    std::mt19937 rng(42);
    std::uniform_int_distribution<int64_t> price_dist(9500, 10500);
    std::uniform_int_distribution<uint64_t> qty_dist(10, 1000);
    std::uniform_int_distribution<int> side_dist(0, 1);

    printf("1. Add Order Latency:\n");
    std::vector<quant::OrderID> order_ids;
    order_ids.reserve(kIterations);

    auto start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < kIterations; ++i) {
        quant::Order* order = quant::OrderMemoryPool::instance().allocate();
        order->order_id = i + 1;
        order->cl_ord_id = i + 1000000;
        order->symbol = 0;
        order->price = price_dist(rng);
        order->leaves_qty = qty_dist(rng);
        order->cum_qty = 0;
        order->side = (side_dist(rng) == 0) ? quant::OrderSide::BUY : quant::OrderSide::SELL;
        order->type = quant::OrderType::LIMIT;
        order->status = quant::OrderStatus::NEW;
        order->timestamp = i;
        order->prev = nullptr;
        order->next = nullptr;
        order->price_level = nullptr;

        if (book.add_order(order)) {
            order_ids.push_back(order->order_id);
        }
    }
    auto end = std::chrono::high_resolution_clock::now();

    auto duration = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    double ns_per_op = static_cast<double>(duration) / kIterations;
    double ops_per_sec = 1e9 / ns_per_op;

    printf("   Added %d orders in %.3f ms\n", kIterations, duration / 1e6);
    printf("   Bid levels: %zu, Ask levels: %zu\n", book.bid_level_count(), book.ask_level_count());
    printf("   Total orders: %zu\n", book.total_orders());
    printf("   %.2f ns per add\n", ns_per_op);
    printf("   %.2f million adds/sec\n\n", ops_per_sec / 1e6);

    printf("2. Best Price Query:\n");
    int queries = 10000000;
    start = std::chrono::high_resolution_clock::now();
    volatile quant::Price sum_bid = 0;
    volatile quant::Price sum_ask = 0;
    for (int i = 0; i < queries; ++i) {
        sum_bid += book.best_bid_price();
        sum_ask += book.best_ask_price();
    }
    end = std::chrono::high_resolution_clock::now();

    duration = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    double ns_per_query = static_cast<double>(duration) / queries;

    printf("   %d best price queries in %.3f ms\n", queries, duration / 1e6);
    printf("   %.2f ns per query\n", ns_per_query);
    printf("   %.2f million queries/sec\n\n", 1e9 / ns_per_query / 1e6);

    printf("3. Find Order Latency:\n");
    start = std::chrono::high_resolution_clock::now();
    int found = 0;
    for (size_t i = 0; i < order_ids.size() && i < 500000; ++i) {
        quant::Order* o = book.find_order(order_ids[i]);
        if (o != nullptr) found++;
    }
    end = std::chrono::high_resolution_clock::now();

    duration = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    ns_per_op = static_cast<double>(duration) / 500000;

    printf("   %d find operations in %.3f ms (found %d)\n", 500000, duration / 1e6, found);
    printf("   %.2f ns per find\n", ns_per_op);
    printf("   %.2f million finds/sec\n\n", 1e9 / ns_per_op / 1e6);

    printf("4. Cancel Order Latency:\n");
    start = std::chrono::high_resolution_clock::now();
    int cancelled = 0;
    for (size_t i = 0; i < order_ids.size() && i < 500000; ++i) {
        if (book.cancel_order(order_ids[i])) {
            cancelled++;
        }
    }
    end = std::chrono::high_resolution_clock::now();

    duration = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    ns_per_op = static_cast<double>(duration) / 500000;

    printf("   %d cancel operations in %.3f ms (cancelled %d)\n", 500000, duration / 1e6, cancelled);
    printf("   %.2f ns per cancel\n", ns_per_op);
    printf("   %.2f million cancels/sec\n\n", 1e9 / ns_per_op / 1e6);

    printf("5. Price Level Iteration:\n");
    int iter_count = 100000;
    start = std::chrono::high_resolution_clock::now();
    uint64_t total_qty = 0;
    for (int i = 0; i < iter_count; ++i) {
        book.iterate_bids([&](quant::PriceLevel* level) {
            total_qty += level->total_qty;
            return true;
        });
        book.iterate_asks([&](quant::PriceLevel* level) {
            total_qty += level->total_qty;
            return true;
        });
    }
    end = std::chrono::high_resolution_clock::now();

    duration = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    ns_per_op = static_cast<double>(duration) / iter_count;

    printf("   %d full book iterations in %.3f ms\n", iter_count, duration / 1e6);
    printf("   %.2f ns per iteration\n", ns_per_op);
    printf("   %.2f million iterations/sec\n\n", 1e9 / ns_per_op / 1e6);

    printf("6. Sequential fill simulation:\n");
    quant::LimitOrderBook book2;
    std::vector<quant::Order*> orders;
    const int kNumOrders = 100000;

    for (int i = 0; i < kNumOrders; ++i) {
        quant::Order* order = quant::OrderMemoryPool::instance().allocate();
        order->order_id = i + 1;
        order->cl_ord_id = i + 1000000;
        order->symbol = 0;
        order->price = 10000 + (i % 100);
        order->leaves_qty = 10;
        order->cum_qty = 0;
        order->side = quant::OrderSide::SELL;
        order->type = quant::OrderType::LIMIT;
        order->status = quant::OrderStatus::NEW;
        order->timestamp = i;
        order->prev = nullptr;
        order->next = nullptr;
        order->price_level = nullptr;
        book2.add_order(order);
        orders.push_back(order);
    }

    start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < kNumOrders / 10; ++i) {
        quant::Order* taker = quant::OrderMemoryPool::instance().allocate();
        taker->order_id = kNumOrders + i + 1;
        taker->cl_ord_id = kNumOrders + i + 1000000;
        taker->symbol = 0;
        taker->price = 11000;
        taker->leaves_qty = 100;
        taker->cum_qty = 0;
        taker->side = quant::OrderSide::BUY;
        taker->type = quant::OrderType::LIMIT;
        taker->status = quant::OrderStatus::NEW;
        taker->timestamp = kNumOrders + i;
        taker->prev = nullptr;
        taker->next = nullptr;
        taker->price_level = nullptr;

        while (taker->leaves_qty > 0 && book2.has_asks()) {
            quant::PriceLevel* best_ask = book2.best_ask_level();
            if (best_ask == nullptr || best_ask->price > taker->price) break;

            quant::Order* maker = best_ask->head;
            while (maker != nullptr && taker->leaves_qty > 0) {
                quant::Order* next = maker->next;
                uint64_t trade_qty = std::min(maker->leaves_qty, taker->leaves_qty);
                maker->leaves_qty -= trade_qty;
                maker->cum_qty += trade_qty;
                taker->leaves_qty -= trade_qty;
                taker->cum_qty += trade_qty;

                if (maker->leaves_qty == 0) {
                    book2.remove_from_level(best_ask, maker);
                    quant::OrderMemoryPool::instance().deallocate(maker);
                }
                maker = next;
            }
            if (best_ask->order_count == 0) {
                book2.remove_empty_ask_level(best_ask->price);
            }
        }
        quant::OrderMemoryPool::instance().deallocate(taker);
    }
    end = std::chrono::high_resolution_clock::now();

    duration = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    int num_fills = kNumOrders / 10;
    double ns_per_fill = static_cast<double>(duration) / num_fills;

    printf("   %d order fills in %.3f ms\n", num_fills, duration / 1e6);
    printf("   %.2f ns per fill\n", ns_per_fill);
    printf("   %.2f million fills/sec\n\n", 1e9 / ns_per_fill / 1e6);

    printf("Benchmark complete.\n");
    return 0;
}
