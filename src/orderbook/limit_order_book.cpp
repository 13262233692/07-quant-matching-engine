#include "limit_order_book.h"

namespace quant {

LimitOrderBook::LimitOrderBook() noexcept = default;

PriceLevel* LimitOrderBook::get_or_create_bid_level(Price price) noexcept {
    auto it = bids_.find(price);
    if (it != bids_.end()) {
        return &it->second;
    }

    auto result = bids_.emplace(price, PriceLevel{price, 0, 0, nullptr, nullptr, nullptr, nullptr, 0, 0});
    return &result.first->second;
}

PriceLevel* LimitOrderBook::get_or_create_ask_level(Price price) noexcept {
    auto it = asks_.find(price);
    if (it != asks_.end()) {
        return &it->second;
    }

    auto result = asks_.emplace(price, PriceLevel{price, 0, 0, nullptr, nullptr, nullptr, nullptr, 0, 0});
    return &result.first->second;
}

void LimitOrderBook::remove_empty_bid_level(Price price) noexcept {
    auto it = bids_.find(price);
    if (it != bids_.end() && it->second.order_count == 0 && it->second.hidden_order_count == 0) {
        bids_.erase(it);
    }
}

void LimitOrderBook::remove_empty_ask_level(Price price) noexcept {
    auto it = asks_.find(price);
    if (it != asks_.end() && it->second.order_count == 0 && it->second.hidden_order_count == 0) {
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
}

void LimitOrderBook::add_to_hidden_queue(PriceLevel* level, Order* order) noexcept {
    order->hidden_prev = level->hidden_tail;
    order->hidden_next = nullptr;

    if (level->hidden_tail != nullptr) {
        level->hidden_tail->hidden_next = order;
    } else {
        level->hidden_head = order;
    }

    level->hidden_tail = order;
    level->hidden_order_count++;
    level->hidden_total_qty += order->hidden_qty;
}

void LimitOrderBook::remove_from_hidden_queue(PriceLevel* level, Order* order) noexcept {
    if (order->hidden_prev != nullptr) {
        order->hidden_prev->hidden_next = order->hidden_next;
    } else {
        level->hidden_head = order->hidden_next;
    }

    if (order->hidden_next != nullptr) {
        order->hidden_next->hidden_prev = order->hidden_prev;
    } else {
        level->hidden_tail = order->hidden_prev;
    }

    level->hidden_order_count--;
    level->hidden_total_qty -= order->hidden_qty;

    order->hidden_prev = nullptr;
    order->hidden_next = nullptr;
}

bool LimitOrderBook::replenish_iceberg(Order* order, PriceLevel* level) noexcept {
    if (!order->is_iceberg || order->hidden_qty == 0) {
        return false;
    }

    const Quantity replenish_qty = std::min(order->max_display_qty, order->hidden_qty);

    order->leaves_qty = replenish_qty;
    order->hidden_qty -= replenish_qty;
    order->timestamp = current_timestamp();

    level->hidden_total_qty -= replenish_qty;

    remove_from_hidden_queue(level, order);

    add_to_level(level, order);

    if (order->hidden_qty > 0) {
        add_to_hidden_queue(level, order);
    }

    return true;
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

    if (order->type == OrderType::LIMIT && order->is_iceberg && order->max_display_qty > 0) {
        const Quantity total_qty = order->leaves_qty;

        if (total_qty > order->max_display_qty) {
            order->hidden_qty = total_qty - order->max_display_qty;
            order->leaves_qty = order->max_display_qty;
            add_to_level(level, order);
            add_to_hidden_queue(level, order);
        } else {
            order->hidden_qty = 0;
            order->is_iceberg = false;
            add_to_level(level, order);
        }
    } else {
        order->hidden_qty = 0;
        order->max_display_qty = 0;
        order->is_iceberg = false;
        add_to_level(level, order);
    }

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
        if (order->is_iceberg && order->hidden_qty > 0) {
            remove_from_hidden_queue(level, order);
        }

        if (order->leaves_qty > 0) {
            remove_from_level(level, order);
        }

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

    if (price_changed || new_qty > order->leaves_qty + order->cum_qty + order->hidden_qty) {
        if (order->is_iceberg && order->hidden_qty > 0) {
            remove_from_hidden_queue(old_level, order);
        }
        if (order->leaves_qty > 0) {
            remove_from_level(old_level, order);
        }

        order->price = new_price;
        const Quantity total_new_qty = new_qty - order->cum_qty;

        if (order->is_iceberg && total_new_qty > order->max_display_qty) {
            order->leaves_qty = order->max_display_qty;
            order->hidden_qty = total_new_qty - order->max_display_qty;
        } else {
            order->leaves_qty = total_new_qty;
            order->hidden_qty = 0;
        }

        order->timestamp = current_timestamp();

        PriceLevel* new_level = (order->side == OrderSide::BUY)
            ? get_or_create_bid_level(new_price)
            : get_or_create_ask_level(new_price);

        if (order->leaves_qty > 0) {
            add_to_level(new_level, order);
        }
        if (order->hidden_qty > 0) {
            add_to_hidden_queue(new_level, order);
        }

        if (order->side == OrderSide::BUY) {
            remove_empty_bid_level(old_price);
        } else {
            remove_empty_ask_level(old_price);
        }
    } else {
        const Quantity total_current = order->leaves_qty + order->hidden_qty;
        const Quantity new_total = new_qty - order->cum_qty;
        const Quantity qty_diff = total_current - new_total;

        if (order->hidden_qty >= qty_diff) {
            order->hidden_qty -= qty_diff;
            old_level->hidden_total_qty -= qty_diff;
        } else {
            const Quantity from_hidden = order->hidden_qty;
            const Quantity from_visible = qty_diff - from_hidden;
            order->hidden_qty = 0;
            order->leaves_qty -= from_visible;
            old_level->hidden_total_qty -= from_hidden;
            old_level->total_qty -= from_visible;
        }

        if (order->is_iceberg && order->leaves_qty == 0 && order->hidden_qty > 0) {
            const Quantity replenish_qty = std::min(order->max_display_qty, order->hidden_qty);
            order->leaves_qty = replenish_qty;
            order->hidden_qty -= replenish_qty;
            old_level->hidden_total_qty -= replenish_qty;
            old_level->total_qty += replenish_qty;
            remove_from_hidden_queue(old_level, order);
            add_to_level(old_level, order);
            if (order->hidden_qty > 0) {
                add_to_hidden_queue(old_level, order);
            }
        }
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
