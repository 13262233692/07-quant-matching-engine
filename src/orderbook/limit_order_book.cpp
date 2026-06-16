#include "limit_order_book.h"

namespace quant {

LimitOrderBook::LimitOrderBook() noexcept = default;

PriceLevel* LimitOrderBook::get_or_create_bid_level(Price price) noexcept {
    auto it = bids_.find(price);
    if (it != bids_.end()) {
        return &it->second;
    }

    auto result = bids_.emplace(price, PriceLevel{price, 0, nullptr, nullptr, 0});
    return &result.first->second;
}

PriceLevel* LimitOrderBook::get_or_create_ask_level(Price price) noexcept {
    auto it = asks_.find(price);
    if (it != asks_.end()) {
        return &it->second;
    }

    auto result = asks_.emplace(price, PriceLevel{price, 0, nullptr, nullptr, 0});
    return &result.first->second;
}

void LimitOrderBook::remove_empty_bid_level(Price price) noexcept {
    auto it = bids_.find(price);
    if (it != bids_.end() && it->second.order_count == 0) {
        bids_.erase(it);
    }
}

void LimitOrderBook::remove_empty_ask_level(Price price) noexcept {
    auto it = asks_.find(price);
    if (it != asks_.end() && it->second.order_count == 0) {
        asks_.erase(it);
    }
}

void LimitOrderBook::add_to_level(PriceLevel* level, Order* order) noexcept {
    order->prev = level->tail;
    order->next = nullptr;
    order->price_level = level;

    if (level->tail != nullptr) {
        level->tail->next = order;
    } else {
        level->head = order;
    }

    level->tail = order;
    level->order_count++;
    level->total_qty += order->leaves_qty;
}

void LimitOrderBook::remove_from_level(PriceLevel* level, Order* order) noexcept {
    if (order->prev != nullptr) {
        order->prev->next = order->next;
    } else {
        level->head = order->next;
    }

    if (order->next != nullptr) {
        order->next->prev = order->prev;
    } else {
        level->tail = order->prev;
    }

    level->order_count--;
    level->total_qty -= order->leaves_qty;

    order->prev = nullptr;
    order->next = nullptr;
    order->price_level = nullptr;
}

bool LimitOrderBook::add_order(Order* order) noexcept {
    if (order == nullptr || order->order_id == INVALID_ORDER_ID) {
        return false;
    }

    auto it = order_map_.find(order->order_id);
    if (it != order_map_.end()) {
        return false;
    }

    PriceLevel* level = (order->side == OrderSide::BUY)
        ? get_or_create_bid_level(order->price)
        : get_or_create_ask_level(order->price);

    add_to_level(level, order);
    order_map_[order->order_id] = order;

    return true;
}

bool LimitOrderBook::cancel_order(OrderID order_id) noexcept {
    auto it = order_map_.find(order_id);
    if (it == order_map_.end()) {
        return false;
    }

    Order* order = it->second;
    auto* level = static_cast<PriceLevel*>(order->price_level);

    if (level != nullptr) {
        remove_from_level(level, order);

        if (order->side == OrderSide::BUY) {
            remove_empty_bid_level(level->price);
        } else {
            remove_empty_ask_level(level->price);
        }
    }

    order_map_.erase(it);
    order->status = OrderStatus::CANCELLED;

    return true;
}

bool LimitOrderBook::modify_order(
    OrderID order_id,
    Price new_price,
    Quantity new_qty
) noexcept {
    auto it = order_map_.find(order_id);
    if (it == order_map_.end()) {
        return false;
    }

    Order* order = it->second;
    auto* old_level = static_cast<PriceLevel*>(order->price_level);

    if (old_level == nullptr) {
        return false;
    }

    const Price old_price = order->price;
    const bool price_changed = (old_price != new_price);

    if (price_changed || new_qty > order->leaves_qty + order->cum_qty) {
        remove_from_level(old_level, order);

        order->price = new_price;
        order->leaves_qty = new_qty - order->cum_qty;
        order->timestamp = current_timestamp();

        PriceLevel* new_level = (order->side == OrderSide::BUY)
            ? get_or_create_bid_level(new_price)
            : get_or_create_ask_level(new_price);

        add_to_level(new_level, order);

        if (order->side == OrderSide::BUY) {
            remove_empty_bid_level(old_price);
        } else {
            remove_empty_ask_level(old_price);
        }
    } else {
        const Quantity qty_diff = (order->leaves_qty + order->cum_qty) - new_qty;
        order->leaves_qty -= qty_diff;
        old_level->total_qty -= qty_diff;
    }

    return true;
}

Order* LimitOrderBook::find_order(OrderID order_id) noexcept {
    auto it = order_map_.find(order_id);
    if (it != order_map_.end()) {
        return it->second;
    }
    return nullptr;
}

Price LimitOrderBook::best_bid_price() const noexcept {
    if (bids_.empty()) return PRICE_MIN;
    return bids_.begin()->first;
}

Price LimitOrderBook::best_ask_price() const noexcept {
    if (asks_.empty()) return PRICE_MAX;
    return asks_.begin()->first;
}

PriceLevel* LimitOrderBook::best_bid_level() const noexcept {
    if (bids_.empty()) return nullptr;
    return const_cast<PriceLevel*>(&bids_.begin()->second);
}

PriceLevel* LimitOrderBook::best_ask_level() const noexcept {
    if (asks_.empty()) return nullptr;
    return const_cast<PriceLevel*>(&asks_.begin()->second);
}

Quantity LimitOrderBook::best_bid_qty() const noexcept {
    if (bids_.empty()) return 0;
    return bids_.begin()->second.total_qty;
}

Quantity LimitOrderBook::best_ask_qty() const noexcept {
    if (asks_.empty()) return 0;
    return asks_.begin()->second.total_qty;
}

}
