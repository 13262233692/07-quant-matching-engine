#include <cassert>
#include <cstdio>
#include "matching_engine.h"

int main() {
    printf("=== Matching Engine Tests ===\n");

    auto& engine = quant::MatchingEngine::instance();
    engine.start();

    printf("Test 1: Basic matching - buy market order... ");
    quant::OrderBookManager::instance();

    quant::LimitOrderBook* book = quant::OrderBookManager::instance().get_book(0);
    assert(book != nullptr);

    quant::Order* sell_order = quant::OrderMemoryPool::instance().allocate();
    sell_order->order_id = engine.next_order_id();
    sell_order->cl_ord_id = 1;
    sell_order->symbol = 0;
    sell_order->price = 10000;
    sell_order->leaves_qty = 100;
    sell_order->cum_qty = 0;
    sell_order->side = quant::OrderSide::SELL;
    sell_order->type = quant::OrderType::LIMIT;
    sell_order->status = quant::OrderStatus::NEW;
    sell_order->timestamp = 0;
    sell_order->prev = nullptr;
    sell_order->next = nullptr;
    sell_order->price_level = nullptr;
    book->add_order(sell_order);

    quant::OrderRequest req{};
    req.type = quant::OrderRequest::Type::NEW;
    req.data.new_order.cl_ord_id = 2;
    req.data.new_order.symbol = 0;
    req.data.new_order.price = 0;
    req.data.new_order.qty = 50;
    req.data.new_order.side = quant::OrderSide::BUY;
    req.data.new_order.ord_type = quant::OrderType::MARKET;
    req.arrival_time = quant::current_timestamp();

    quant::OrderResponse resp{};
    quant::TradeRecord trades{};
    engine.process_request(req, resp, trades);

    assert(resp.status == quant::OrderStatus::FILLED);
    assert(resp.cum_qty == 50);
    assert(resp.leaves_qty == 0);
    assert(trades.count == 1);
    assert(trades.trades[0].quantity == 50);
    assert(trades.trades[0].price == 10000);
    assert(sell_order->leaves_qty == 50);
    assert(sell_order->cum_qty == 50);
    printf("OK\n");

    printf("Test 2: Limit order matching... ");
    quant::OrderRequest req2{};
    req2.type = quant::OrderRequest::Type::NEW;
    req2.data.new_order.cl_ord_id = 3;
    req2.data.new_order.symbol = 0;
    req2.data.new_order.price = 10000;
    req2.data.new_order.qty = 100;
    req2.data.new_order.side = quant::OrderSide::BUY;
    req2.data.new_order.ord_type = quant::OrderType::LIMIT;
    req2.arrival_time = quant::current_timestamp();

    quant::OrderResponse resp2{};
    quant::TradeRecord trades2{};
    engine.process_request(req2, resp2, trades2);

    assert(resp2.status == quant::OrderStatus::PARTIAL_FILL);
    assert(resp2.cum_qty == 50);
    assert(resp2.leaves_qty == 50);
    assert(trades2.count == 1);
    assert(sell_order->leaves_qty == 0);
    assert(sell_order->status == quant::OrderStatus::FILLED);

    quant::Order* resting_buy = book->find_order(resp2.order_id);
    assert(resting_buy != nullptr);
    assert(resting_buy->leaves_qty == 50);
    assert(book->best_bid_price() == 10000);
    assert(book->best_bid_qty() == 50);
    printf("OK\n");

    printf("Test 3: Cancel order... ");
    quant::OrderRequest cancel_req{};
    cancel_req.type = quant::OrderRequest::Type::CANCEL;
    cancel_req.data.cancel.order_id = resp2.order_id;
    cancel_req.data.cancel.cl_ord_id = 4;
    cancel_req.arrival_time = quant::current_timestamp();

    quant::OrderResponse cancel_resp{};
    quant::TradeRecord cancel_trades{};
    engine.process_request(cancel_req, cancel_resp, cancel_trades);

    assert(cancel_resp.status == quant::OrderStatus::CANCELLED);
    assert(book->find_order(resp2.order_id) == nullptr);
    assert(!book->has_bids());
    printf("OK\n");

    printf("Test 4: No matching (price too low)... ");
    quant::Order* sell_order2 = quant::OrderMemoryPool::instance().allocate();
    sell_order2->order_id = engine.next_order_id();
    sell_order2->cl_ord_id = 5;
    sell_order2->symbol = 0;
    sell_order2->price = 10100;
    sell_order2->leaves_qty = 200;
    sell_order2->cum_qty = 0;
    sell_order2->side = quant::OrderSide::SELL;
    sell_order2->type = quant::OrderType::LIMIT;
    sell_order2->status = quant::OrderStatus::NEW;
    sell_order2->timestamp = 1;
    sell_order2->prev = nullptr;
    sell_order2->next = nullptr;
    sell_order2->price_level = nullptr;
    book->add_order(sell_order2);

    quant::OrderRequest req3{};
    req3.type = quant::OrderRequest::Type::NEW;
    req3.data.new_order.cl_ord_id = 6;
    req3.data.new_order.symbol = 0;
    req3.data.new_order.price = 10000;
    req3.data.new_order.qty = 100;
    req3.data.new_order.side = quant::OrderSide::BUY;
    req3.data.new_order.ord_type = quant::OrderType::LIMIT;
    req3.arrival_time = quant::current_timestamp();

    quant::OrderResponse resp3{};
    quant::TradeRecord trades3{};
    engine.process_request(req3, resp3, trades3);

    assert(resp3.status == quant::OrderStatus::NEW);
    assert(resp3.cum_qty == 0);
    assert(resp3.leaves_qty == 100);
    assert(trades3.count == 0);
    assert(sell_order2->leaves_qty == 200);
    assert(book->best_bid_price() == 10000);
    assert(book->best_ask_price() == 10100);
    printf("OK\n");

    printf("Test 5: Multi-level matching... ");
    quant::Order* sell1 = quant::OrderMemoryPool::instance().allocate();
    sell1->order_id = engine.next_order_id();
    sell1->cl_ord_id = 7;
    sell1->symbol = 0;
    sell1->price = 10050;
    sell1->leaves_qty = 50;
    sell1->cum_qty = 0;
    sell1->side = quant::OrderSide::SELL;
    sell1->type = quant::OrderType::LIMIT;
    sell1->status = quant::OrderStatus::NEW;
    sell1->timestamp = 2;
    sell1->prev = nullptr;
    sell1->next = nullptr;
    sell1->price_level = nullptr;
    book->add_order(sell1);

    quant::Order* sell2 = quant::OrderMemoryPool::instance().allocate();
    sell2->order_id = engine.next_order_id();
    sell2->cl_ord_id = 8;
    sell2->symbol = 0;
    sell2->price = 10075;
    sell2->leaves_qty = 100;
    sell2->cum_qty = 0;
    sell2->side = quant::OrderSide::SELL;
    sell2->type = quant::OrderType::LIMIT;
    sell2->status = quant::OrderStatus::NEW;
    sell2->timestamp = 3;
    sell2->prev = nullptr;
    sell2->next = nullptr;
    sell2->price_level = nullptr;
    book->add_order(sell2);

    quant::OrderRequest req4{};
    req4.type = quant::OrderRequest::Type::NEW;
    req4.data.new_order.cl_ord_id = 9;
    req4.data.new_order.symbol = 0;
    req4.data.new_order.price = 10075;
    req4.data.new_order.qty = 200;
    req4.data.new_order.side = quant::OrderSide::BUY;
    req4.data.new_order.ord_type = quant::OrderType::LIMIT;
    req4.arrival_time = quant::current_timestamp();

    quant::OrderResponse resp4{};
    quant::TradeRecord trades4{};
    engine.process_request(req4, resp4, trades4);

    assert(trades4.count == 2);
    assert(resp4.status == quant::OrderStatus::PARTIAL_FILL);
    assert(resp4.cum_qty == 150);
    assert(resp4.leaves_qty == 50);
    assert(sell1->leaves_qty == 0);
    assert(sell2->leaves_qty == 0);
    assert(sell_order2->leaves_qty == 200);
    printf("OK\n");

    printf("Test 6: Modify order... ");
    quant::OrderID resting_id = resp4.order_id;
    quant::OrderRequest modify_req{};
    modify_req.type = quant::OrderRequest::Type::MODIFY;
    modify_req.data.modify.order_id = resting_id;
    modify_req.data.modify.cl_ord_id = 10;
    modify_req.data.modify.new_price = 10100;
    modify_req.data.modify.new_qty = 100;
    modify_req.arrival_time = quant::current_timestamp();

    quant::OrderResponse modify_resp{};
    quant::TradeRecord modify_trades{};
    engine.process_request(modify_req, modify_resp, modify_trades);

    assert(modify_resp.status == quant::OrderStatus::PARTIAL_FILL);
    assert(modify_resp.cum_qty == 100);
    assert(modify_resp.leaves_qty == 0);
    assert(sell_order2->leaves_qty == 150);
    printf("OK\n");

    printf("Test 7: Invalid order rejection... ");
    quant::OrderRequest invalid_req{};
    invalid_req.type = quant::OrderRequest::Type::NEW;
    invalid_req.data.new_order.cl_ord_id = 11;
    invalid_req.data.new_order.symbol = 0;
    invalid_req.data.new_order.price = 10000;
    invalid_req.data.new_order.qty = 0;
    invalid_req.data.new_order.side = quant::OrderSide::BUY;
    invalid_req.data.new_order.ord_type = quant::OrderType::LIMIT;
    invalid_req.arrival_time = quant::current_timestamp();

    quant::OrderResponse invalid_resp{};
    quant::TradeRecord invalid_trades{};
    engine.process_request(invalid_req, invalid_resp, invalid_trades);

    assert(invalid_resp.status == quant::OrderStatus::REJECTED);
    assert(invalid_resp.reject_reason == 2);
    printf("OK\n");

    printf("Test 8: Iceberg order matching with replenish... ");
    fflush(stdout);
    quant::LimitOrderBook* book2 = quant::OrderBookManager::instance().get_book(1);
    assert(book2 != nullptr);

    quant::OrderRequest iceberg_req{};
    iceberg_req.type = quant::OrderRequest::Type::NEW;
    iceberg_req.data.new_order.cl_ord_id = 100;
    iceberg_req.data.new_order.symbol = 1;
    iceberg_req.data.new_order.price = 10000;
    iceberg_req.data.new_order.qty = 10000;
    iceberg_req.data.new_order.display_qty = 1000;
    iceberg_req.data.new_order.side = quant::OrderSide::SELL;
    iceberg_req.data.new_order.ord_type = quant::OrderType::LIMIT;
    iceberg_req.arrival_time = quant::current_timestamp();

    quant::OrderResponse iceberg_resp{};
    quant::TradeRecord iceberg_trades{};
    engine.process_request(iceberg_req, iceberg_resp, iceberg_trades);

    assert(iceberg_resp.status == quant::OrderStatus::NEW);
    assert(iceberg_resp.leaves_qty == 1000);
    assert(book2->best_ask_price() == 10000);
    assert(book2->best_ask_qty() == 1000);

    quant::Order* iceberg_maker = book2->find_order(iceberg_resp.order_id);
    assert(iceberg_maker != nullptr);
    assert(iceberg_maker->is_iceberg == true);
    assert(iceberg_maker->leaves_qty == 1000);
    assert(iceberg_maker->hidden_qty == 9000);
    assert(iceberg_maker->max_display_qty == 1000);

    quant::OrderRequest buy_req{};
    buy_req.type = quant::OrderRequest::Type::NEW;
    buy_req.data.new_order.cl_ord_id = 101;
    buy_req.data.new_order.symbol = 1;
    buy_req.data.new_order.price = 10000;
    buy_req.data.new_order.qty = 2500;
    buy_req.data.new_order.display_qty = 0;
    buy_req.data.new_order.side = quant::OrderSide::BUY;
    buy_req.data.new_order.ord_type = quant::OrderType::LIMIT;
    buy_req.arrival_time = quant::current_timestamp();

    quant::OrderResponse buy_resp{};
    quant::TradeRecord buy_trades{};
    engine.process_request(buy_req, buy_resp, buy_trades);

    assert(buy_trades.count == 2);
    assert(buy_trades.trades[0].quantity == 1000);
    assert(buy_trades.trades[1].quantity == 1000);
    assert(buy_resp.status == quant::OrderStatus::PARTIAL_FILL);
    assert(buy_resp.cum_qty == 2000);
    assert(buy_resp.leaves_qty == 500);

    assert(iceberg_maker->leaves_qty == 1000);
    assert(iceberg_maker->hidden_qty == 8000);
    assert(book2->best_ask_qty() == 1000);

    auto* level = book2->best_ask_level();
    assert(level->tail == iceberg_maker);
    printf("OK\n");

    printf("Test 9: Iceberg order fully matched... ");
    fflush(stdout);
    quant::LimitOrderBook* book3 = quant::OrderBookManager::instance().get_book(2);
    assert(book3 != nullptr);

    quant::OrderRequest small_iceberg{};
    small_iceberg.type = quant::OrderRequest::Type::NEW;
    small_iceberg.data.new_order.cl_ord_id = 200;
    small_iceberg.data.new_order.symbol = 2;
    small_iceberg.data.new_order.price = 50000;
    small_iceberg.data.new_order.qty = 2500;
    small_iceberg.data.new_order.display_qty = 1000;
    small_iceberg.data.new_order.side = quant::OrderSide::SELL;
    small_iceberg.data.new_order.ord_type = quant::OrderType::LIMIT;
    small_iceberg.arrival_time = quant::current_timestamp();

    quant::OrderResponse small_resp{};
    quant::TradeRecord small_trades{};
    engine.process_request(small_iceberg, small_resp, small_trades);

    quant::OrderRequest buy_all{};
    buy_all.type = quant::OrderRequest::Type::NEW;
    buy_all.data.new_order.cl_ord_id = 201;
    buy_all.data.new_order.symbol = 2;
    buy_all.data.new_order.price = 50000;
    buy_all.data.new_order.qty = 2500;
    buy_all.data.new_order.display_qty = 0;
    buy_all.data.new_order.side = quant::OrderSide::BUY;
    buy_all.data.new_order.ord_type = quant::OrderType::LIMIT;
    buy_all.arrival_time = quant::current_timestamp();

    quant::OrderResponse buy_all_resp{};
    quant::TradeRecord buy_all_trades{};
    engine.process_request(buy_all, buy_all_resp, buy_all_trades);

    assert(buy_all_trades.count == 3);
    assert(buy_all_trades.trades[0].quantity == 1000);
    assert(buy_all_trades.trades[1].quantity == 1000);
    assert(buy_all_trades.trades[2].quantity == 500);
    assert(buy_all_resp.status == quant::OrderStatus::FILLED);
    assert(buy_all_resp.cum_qty == 2500);
    assert(buy_all_resp.leaves_qty == 0);
    assert(book3->best_ask_price() != 50000 || book3->best_ask_qty() == 0);
    printf("OK\n");

    printf("Test 10: Iceberg order response does not expose hidden qty... ");
    fflush(stdout);
    quant::LimitOrderBook* book4 = quant::OrderBookManager::instance().get_book(3);
    assert(book4 != nullptr);

    quant::OrderRequest hidden_test{};
    hidden_test.type = quant::OrderRequest::Type::NEW;
    hidden_test.data.new_order.cl_ord_id = 300;
    hidden_test.data.new_order.symbol = 3;
    hidden_test.data.new_order.price = 30000;
    hidden_test.data.new_order.qty = 100000;
    hidden_test.data.new_order.display_qty = 1000;
    hidden_test.data.new_order.side = quant::OrderSide::BUY;
    hidden_test.data.new_order.ord_type = quant::OrderType::LIMIT;
    hidden_test.arrival_time = quant::current_timestamp();

    quant::OrderResponse hidden_resp{};
    quant::TradeRecord hidden_trades{};
    engine.process_request(hidden_test, hidden_resp, hidden_trades);

    assert(hidden_resp.status == quant::OrderStatus::NEW);
    assert(hidden_resp.leaves_qty == 1000);
    assert(hidden_resp.leaves_qty != 100000);
    assert(book4->best_bid_qty() == 1000);
    assert(book4->best_bid_price() == 30000);
    printf("OK\n");

    printf("All matching engine tests passed!\n\n");

    engine.stop();
    return 0;
}
