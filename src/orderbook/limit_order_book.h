#pragma once

#include <cstdint>
#include <map>
#include <unordered_map>
#include "types.h"
#include "memory_pool.h"

namespace quant {

struct PriceLevel {
    Price price;
    Quantity total_qty;
    Quantity hidden_total_qty;
    Order* head;
    Order* tail;
    Order* hidden_head;
    Order* hidden_tail;
    uint32_t order_count;
    uint32_t hidden_order_count;
};

class LimitOrderBook {
public:
    LimitOrderBook() noexcept;
    ~LimitOrderBook() = default;

    LimitOrderBook(const LimitOrderBook&) = delete;
    LimitOrderBook& operator=(const LimitOrderBook&) = delete;

    [[nodiscard]] bool add_order(Order* order) noexcept;

    [[nodiscard]] bool cancel_order(OrderID order_id) noexcept;

    [[nodiscard]] bool modify_order(
        OrderID order_id,
        Price new_price,
        Quantity new_qty
    ) noexcept;

    [[nodiscard]] Order* find_order(OrderID order_id) noexcept;

    [[nodiscard]] Price best_bid_price() const noexcept;
    [[nodiscard]] Price best_ask_price() const noexcept;

    [[nodiscard]] PriceLevel* best_bid_level() const noexcept;
    [[nodiscard]] PriceLevel* best_ask_level() const noexcept;

    [[nodiscard]] Quantity best_bid_qty() const noexcept;
    [[nodiscard]] Quantity best_ask_qty() const noexcept;

    [[nodiscard]] bool has_bids() const noexcept { return !bids_.empty(); }
    [[nodiscard]] bool has_asks() const noexcept { return !asks_.empty(); }

    [[nodiscard]] size_t total_orders() const noexcept { return order_map_.size(); }
    [[nodiscard]] size_t bid_level_count() const noexcept { return bids_.size(); }
    [[nodiscard]] size_t ask_level_count() const noexcept { return asks_.size(); }

    template <typename Func>
    void iterate_bids(Func&& func) noexcept {
        for (auto it = bids_.rbegin(); it != bids_.rend(); ++it) {
            if (!func(&it->second)) break;
        }
    }

    template <typename Func>
    void iterate_asks(Func&& func) noexcept {
        for (auto& [price, level] : asks_) {
            if (!func(&level)) break;
        }
    }

    void remove_from_level(PriceLevel* level, Order* order) noexcept;
    void add_to_level(PriceLevel* level, Order* order) noexcept;

    void add_to_hidden_queue(PriceLevel* level, Order* order) noexcept;
    void remove_from_hidden_queue(PriceLevel* level, Order* order) noexcept;

    [[nodiscard]] bool replenish_iceberg(Order* order, PriceLevel* level) noexcept;

    void remove_empty_bid_level(Price price) noexcept;
    void remove_empty_ask_level(Price price) noexcept;

private:
    std::map<Price, PriceLevel, std::greater<Price>> bids_;
    std::map<Price, PriceLevel, std::less<Price>> asks_;
    std::unordered_map<OrderID, Order*> order_map_;

    [[nodiscard]] PriceLevel* get_or_create_bid_level(Price price) noexcept;
    [[nodiscard]] PriceLevel* get_or_create_ask_level(Price price) noexcept;
};

class OrderBookManager {
public:
    static OrderBookManager& instance() noexcept {
        static OrderBookManager manager;
        return manager;
    }

    [[nodiscard]] LimitOrderBook* get_book(SymbolID symbol) noexcept {
        if (symbol >= MAX_SYMBOLS) return nullptr;
        return &books_[symbol];
    }

private:
    OrderBookManager() = default;
    LimitOrderBook books_[MAX_SYMBOLS];
};

}
