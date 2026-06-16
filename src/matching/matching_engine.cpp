#include "matching_engine.h"
#include <thread>

namespace quant {

void MatchingEngine::start() noexcept {
    running_.store(true, std::memory_order_release);
}

void MatchingEngine::stop() noexcept {
    running_.store(false, std::memory_order_release);
}

void MatchingEngine::process_request(
    const OrderRequest& req,
    OrderResponse& resp,
    TradeRecord& trades
) noexcept {
    trades.count = 0;
    orders_processed_.fetch_add(1, std::memory_order_acq_rel);

    switch (req.type) {
        case OrderRequest::Type::NEW:
            process_new_order(req, resp, trades);
            break;
        case OrderRequest::Type::CANCEL:
            process_cancel_order(req, resp, trades);
            break;
        case OrderRequest::Type::MODIFY:
            process_modify_order(req, resp, trades);
            break;
        default:
            resp.status = OrderStatus::REJECTED;
            resp.reject_reason = 1;
            break;
    }
}

void MatchingEngine::process_new_order(
    const OrderRequest& req,
    OrderResponse& resp,
    TradeRecord& trades
) noexcept {
    const auto& new_req = req.data.new_order;

    if (new_req.qty == 0) {
        resp.status = OrderStatus::REJECTED;
        resp.reject_reason = 2;
        resp.cl_ord_id = new_req.cl_ord_id;
        resp.order_id = INVALID_ORDER_ID;
        return;
    }

    Order* order = OrderMemoryPool::instance().allocate();
    if (order == nullptr) {
        resp.status = OrderStatus::REJECTED;
        resp.reject_reason = 3;
        resp.cl_ord_id = new_req.cl_ord_id;
        resp.order_id = INVALID_ORDER_ID;
        return;
    }

    const OrderID order_id = next_order_id();

    order->order_id = order_id;
    order->cl_ord_id = new_req.cl_ord_id;
    order->symbol = new_req.symbol;
    order->price = new_req.price;
    order->leaves_qty = new_req.qty;
    order->cum_qty = 0;
    order->hidden_qty = 0;
    order->max_display_qty = new_req.display_qty;
    order->is_iceberg = (new_req.display_qty > 0 && new_req.display_qty < new_req.qty);
    order->side = new_req.side;
    order->type = new_req.ord_type;
    order->status = OrderStatus::NEW;
    order->timestamp = req.arrival_time;
    order->prev = nullptr;
    order->next = nullptr;
    order->hidden_prev = nullptr;
    order->hidden_next = nullptr;
    order->price_level = nullptr;

    resp.order_id = order_id;
    resp.cl_ord_id = new_req.cl_ord_id;
    resp.price = new_req.price;

    LimitOrderBook* book = OrderBookManager::instance().get_book(new_req.symbol);
    if (book == nullptr) {
        OrderMemoryPool::instance().deallocate(order);
        resp.status = OrderStatus::REJECTED;
        resp.reject_reason = 4;
        return;
    }

    match_order(order, book, trades);

    if (order->leaves_qty > 0) {
        if (order->type != OrderType::MARKET) {
            book->add_order(order);
            resp.status = OrderStatus::NEW;
        } else {
            resp.status = (order->cum_qty > 0) ? OrderStatus::PARTIAL_FILL : OrderStatus::REJECTED;
            resp.reject_reason = (order->cum_qty > 0) ? 0 : 5;
            OrderMemoryPool::instance().deallocate(order);
        }
    } else {
        resp.status = OrderStatus::FILLED;
        OrderMemoryPool::instance().deallocate(order);
    }

    resp.cum_qty = order->cum_qty;
    resp.leaves_qty = order->leaves_qty;  // 仅返回可见量，保护暗盘私密性
}

void MatchingEngine::process_cancel_order(
    const OrderRequest& req,
    OrderResponse& resp,
    TradeRecord& trades
) noexcept {
    const auto& cancel_req = req.data.cancel;

    LimitOrderBook* book = OrderBookManager::instance().get_book(0);
    if (book == nullptr) {
        resp.status = OrderStatus::REJECTED;
        resp.reject_reason = 4;
        return;
    }

    Order* order = book->find_order(cancel_req.order_id);
    if (order == nullptr) {
        resp.status = OrderStatus::REJECTED;
        resp.reject_reason = 6;
        resp.order_id = cancel_req.order_id;
        resp.cl_ord_id = cancel_req.cl_ord_id;
        return;
    }

    resp.order_id = cancel_req.order_id;
    resp.cl_ord_id = cancel_req.cl_ord_id;
    resp.price = order->price;
    resp.cum_qty = order->cum_qty;
    resp.leaves_qty = order->leaves_qty;

    if (book->cancel_order(cancel_req.order_id)) {
        resp.status = OrderStatus::CANCELLED;
        resp.leaves_qty = 0;
        OrderMemoryPool::instance().deallocate(order);
    } else {
        resp.status = OrderStatus::REJECTED;
        resp.reject_reason = 7;
    }
}

void MatchingEngine::process_modify_order(
    const OrderRequest& req,
    OrderResponse& resp,
    TradeRecord& trades
) noexcept {
    const auto& modify_req = req.data.modify;

    LimitOrderBook* book = OrderBookManager::instance().get_book(0);
    if (book == nullptr) {
        resp.status = OrderStatus::REJECTED;
        resp.reject_reason = 4;
        return;
    }

    Order* order = book->find_order(modify_req.order_id);
    if (order == nullptr) {
        resp.status = OrderStatus::REJECTED;
        resp.reject_reason = 6;
        resp.order_id = modify_req.order_id;
        resp.cl_ord_id = modify_req.cl_ord_id;
        return;
    }

    resp.order_id = modify_req.order_id;
    resp.cl_ord_id = modify_req.cl_ord_id;
    resp.price = modify_req.new_price;

    if (modify_req.new_qty <= order->cum_qty) {
        resp.status = OrderStatus::REJECTED;
        resp.reject_reason = 8;
        return;
    }

    if (book->modify_order(modify_req.order_id, modify_req.new_price, modify_req.new_qty)) {
        resp.status = OrderStatus::NEW;
        resp.cum_qty = order->cum_qty;
        resp.leaves_qty = order->leaves_qty;

        match_order(order, book, trades);

        if (order->leaves_qty == 0) {
            book->cancel_order(order->order_id);
            resp.status = OrderStatus::FILLED;
            resp.leaves_qty = 0;
            OrderMemoryPool::instance().deallocate(order);
        }
    } else {
        resp.status = OrderStatus::REJECTED;
        resp.reject_reason = 7;
    }
}

void MatchingEngine::match_order(
    Order* taker_order,
    LimitOrderBook* book,
    TradeRecord& trades
) noexcept {
    if (taker_order->leaves_qty == 0) {
        return;
    }

    const bool is_buy = (taker_order->side == OrderSide::BUY);

    if (is_buy) {
        while (taker_order->leaves_qty > 0 && book->has_asks()) {
            PriceLevel* best_ask = book->best_ask_level();
            if (best_ask == nullptr ||
                (taker_order->type != OrderType::MARKET && best_ask->price > taker_order->price)) {
                break;
            }

            Order* maker = best_ask->head;
            while (maker != nullptr && taker_order->leaves_qty > 0) {
                Order* next_maker = maker->next;

                const Quantity trade_qty = std::min(maker->leaves_qty, taker_order->leaves_qty);
                execute_trade(maker, taker_order, best_ask->price, trade_qty, trades);

                if (maker->leaves_qty == 0) {
                    if (maker->is_iceberg && maker->hidden_qty > 0) {
                        book->remove_from_level(best_ask, maker);
                        book->replenish_iceberg(maker, best_ask);
                    } else {
                        book->remove_from_level(best_ask, maker);
                        if (maker->is_iceberg && maker->hidden_qty > 0) {
                            book->remove_from_hidden_queue(best_ask, maker);
                        }
                        OrderMemoryPool::instance().deallocate(maker);
                    }
                }

                maker = next_maker;
            }

            if (best_ask->order_count == 0) {
                book->remove_empty_ask_level(best_ask->price);
            }
        }
    } else {
        while (taker_order->leaves_qty > 0 && book->has_bids()) {
            PriceLevel* best_bid = book->best_bid_level();
            if (best_bid == nullptr ||
                (taker_order->type != OrderType::MARKET && best_bid->price < taker_order->price)) {
                break;
            }

            Order* maker = best_bid->head;
            while (maker != nullptr && taker_order->leaves_qty > 0) {
                Order* next_maker = maker->next;

                const Quantity trade_qty = std::min(maker->leaves_qty, taker_order->leaves_qty);
                execute_trade(maker, taker_order, best_bid->price, trade_qty, trades);

                if (maker->leaves_qty == 0) {
                    if (maker->is_iceberg && maker->hidden_qty > 0) {
                        book->remove_from_level(best_bid, maker);
                        book->replenish_iceberg(maker, best_bid);
                    } else {
                        book->remove_from_level(best_bid, maker);
                        if (maker->is_iceberg && maker->hidden_qty > 0) {
                            book->remove_from_hidden_queue(best_bid, maker);
                        }
                        OrderMemoryPool::instance().deallocate(maker);
                    }
                }

                maker = next_maker;
            }

            if (best_bid->order_count == 0) {
                book->remove_empty_bid_level(best_bid->price);
            }
        }
    }
}

void MatchingEngine::execute_trade(
    Order* maker,
    Order* taker,
    Price price,
    Quantity qty,
    TradeRecord& trades
) noexcept {
    maker->leaves_qty -= qty;
    maker->cum_qty += qty;
    if (maker->leaves_qty == 0) {
        maker->status = OrderStatus::FILLED;
    } else {
        maker->status = OrderStatus::PARTIAL_FILL;
    }

    taker->leaves_qty -= qty;
    taker->cum_qty += qty;
    if (taker->leaves_qty == 0) {
        taker->status = OrderStatus::FILLED;
    } else {
        taker->status = OrderStatus::PARTIAL_FILL;
    }

    if (trades.count < 16) {
        trades.trades[trades.count++] = {
            maker->order_id,
            taker->order_id,
            maker->symbol,
            price,
            qty,
            current_timestamp()
        };
    }

    total_trades_.fetch_add(1, std::memory_order_acq_rel);
}

void MatchingThread::start() noexcept {
    running_.store(true, std::memory_order_release);
    std::thread(&MatchingThread::run, this).detach();
}

void MatchingThread::stop() noexcept {
    running_.store(false, std::memory_order_release);
}

void MatchingThread::run() noexcept {
    MatchingEngine::instance().start();

    auto& ring_buffer = OrderRingBuffer<>::instance().buffer();
    OrderResponse resp{};
    TradeRecord trades{};

    while (running_.load(std::memory_order_acquire)) {
        OrderRequest* req = ring_buffer.front();
        if (req != nullptr) {
            MatchingEngine::instance().process_request(*req, resp, trades);
            ring_buffer.pop_commit();
        } else {
            cpu_pause();
        }
    }

    MatchingEngine::instance().stop();
}

}
