#pragma once

#include <cstdint>
#include <array>
#include "types.h"
#include "limit_order_book.h"
#include "memory_pool.h"
#include "lock_free_ringbuffer.h"

namespace quant {

struct TradeRecord {
    Trade trades[16];
    size_t count;
};

class MatchingEngine {
public:
    static MatchingEngine& instance() noexcept {
        static MatchingEngine engine;
        return engine;
    }

    MatchingEngine(const MatchingEngine&) = delete;
    MatchingEngine& operator=(const MatchingEngine&) = delete;

    void start() noexcept;
    void stop() noexcept;

    void process_request(const OrderRequest& req, OrderResponse& resp, TradeRecord& trades) noexcept;

    [[nodiscard]] bool running() const noexcept { return running_.load(std::memory_order_acquire); }

    [[nodiscard]] OrderID next_order_id() noexcept {
        return next_order_id_.fetch_add(1, std::memory_order_acq_rel) + 1;
    }

    [[nodiscard]] uint64_t total_orders_processed() const noexcept {
        return orders_processed_.load(std::memory_order_acquire);
    }

    [[nodiscard]] uint64_t total_trades() const noexcept {
        return total_trades_.load(std::memory_order_acquire);
    }

private:
    MatchingEngine() noexcept {
        next_order_id_.store(1, std::memory_order_release);
        running_.store(false, std::memory_order_release);
        orders_processed_.store(0, std::memory_order_release);
        total_trades_.store(0, std::memory_order_release);
    }

    std::atomic<OrderID> next_order_id_{1};
    std::atomic<bool> running_{false};
    std::atomic<uint64_t> orders_processed_{0};
    std::atomic<uint64_t> total_trades_{0};

    void process_new_order(
        const OrderRequest& req,
        OrderResponse& resp,
        TradeRecord& trades
    ) noexcept;

    void process_cancel_order(
        const OrderRequest& req,
        OrderResponse& resp,
        TradeRecord& trades
    ) noexcept;

    void process_modify_order(
        const OrderRequest& req,
        OrderResponse& resp,
        TradeRecord& trades
    ) noexcept;

    void match_order(
        Order* taker_order,
        LimitOrderBook* book,
        TradeRecord& trades
    ) noexcept;

    void execute_trade(
        Order* maker,
        Order* taker,
        Price price,
        Quantity qty,
        TradeRecord& trades
    ) noexcept;
};

class MatchingThread {
public:
    static MatchingThread& instance() noexcept {
        static MatchingThread thread;
        return thread;
    }

    MatchingThread(const MatchingThread&) = delete;
    MatchingThread& operator=(const MatchingThread&) = delete;

    void start() noexcept;
    void stop() noexcept;

    [[nodiscard]] bool running() const noexcept {
        return running_.load(std::memory_order_acquire);
    }

private:
    MatchingThread() noexcept {
        running_.store(false, std::memory_order_release);
    }

    std::atomic<bool> running_{false};

    void run() noexcept;
};

}
