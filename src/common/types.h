#pragma once

#include <cstdint>
#include <string_view>
#include <limits>
#include <bit>
#include <chrono>

namespace quant {

using OrderID = uint64_t;
using Price = int64_t;
using Quantity = uint64_t;
using Timestamp = uint64_t;
using SymbolID = uint32_t;
using ClOrdID = uint64_t;

enum class OrderSide : uint8_t {
    BUY = 0,
    SELL = 1
};

enum class OrderType : uint8_t {
    LIMIT = 0,
    MARKET = 1,
    STOP = 2
};

enum class OrderStatus : uint8_t {
    NEW = 0,
    PARTIAL_FILL = 1,
    FILLED = 2,
    CANCELLED = 3,
    REJECTED = 4
};

struct Order {
    OrderID order_id;
    ClOrdID cl_ord_id;
    SymbolID symbol;
    Price price;
    Quantity leaves_qty;
    Quantity cum_qty;
    Quantity hidden_qty;
    Quantity max_display_qty;
    bool is_iceberg;
    OrderSide side;
    OrderType type;
    OrderStatus status;
    Timestamp timestamp;
    Order* prev;
    Order* next;
    Order* hidden_prev;
    Order* hidden_next;
    void* price_level;
};

struct Trade {
    OrderID maker_order_id;
    OrderID taker_order_id;
    SymbolID symbol;
    Price price;
    Quantity quantity;
    Timestamp timestamp;
};

struct OrderRequest {
    enum class Type : uint8_t {
        NEW = 0,
        CANCEL = 1,
        MODIFY = 2
    } type;

    union {
        struct {
            ClOrdID cl_ord_id;
            SymbolID symbol;
            Price price;
            Quantity qty;
            Quantity display_qty;
            OrderSide side;
            OrderType ord_type;
        } new_order;

        struct {
            OrderID order_id;
            ClOrdID cl_ord_id;
        } cancel;

        struct {
            OrderID order_id;
            ClOrdID cl_ord_id;
            Price new_price;
            Quantity new_qty;
        } modify;
    } data;

    Timestamp arrival_time;
};

struct OrderResponse {
    OrderID order_id;
    ClOrdID cl_ord_id;
    OrderStatus status;
    Price price;
    Quantity cum_qty;
    Quantity leaves_qty;
    uint8_t reject_reason;
};

static constexpr Price PRICE_MAX = std::numeric_limits<Price>::max();
static constexpr Price PRICE_MIN = std::numeric_limits<Price>::min();
static constexpr OrderID INVALID_ORDER_ID = 0;
static constexpr SymbolID MAX_SYMBOLS = 1024;

[[nodiscard]] inline Timestamp current_timestamp() noexcept {
    return static_cast<Timestamp>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count()
    );
}

}
