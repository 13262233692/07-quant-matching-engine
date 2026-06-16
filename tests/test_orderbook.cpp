#include <cassert>
#include <cstdio>
#include <vector>
#include "limit_order_book.h"

int main() {
    printf("=== Order Book Tests ===\n");

    printf("Test 1: Basic add order... ");
    quant::LimitOrderBook book;

    quant::Order* order1 = quant::OrderMemoryPool::instance().allocate();
    order1->order_id = 1;
    order1->cl_ord_id = 101;
    order1->symbol = 0;
    order1->price = 10000;
    order1->leaves_qty = 100;
    order1->cum_qty = 0;
    order1->side = quant::OrderSide::BUY;
    order1->type = quant::OrderType::LIMIT;
    order1->status = quant::OrderStatus::NEW;
    order1->timestamp = 0;
    order1->prev = nullptr;
    order1->next = nullptr;
    order1->price_level = nullptr;

    assert(book.add_order(order1));
    assert(book.total_orders() == 1);
    assert(book.bid_level_count() == 1);
    assert(book.best_bid_price() == 10000);
    assert(book.best_bid_qty() == 100);
    printf("OK\n");

    printf("Test 2: Multiple price levels... ");
    quant::Order* order2 = quant::OrderMemoryPool::instance().allocate();
    order2->order_id = 2;
    order2->cl_ord_id = 102;
    order2->symbol = 0;
    order2->price = 9999;
    order2->leaves_qty = 200;
    order2->cum_qty = 0;
    order2->side = quant::OrderSide::BUY;
    order2->type = quant::OrderType::LIMIT;
    order2->status = quant::OrderStatus::NEW;
    order2->timestamp = 1;
    order2->prev = nullptr;
    order2->next = nullptr;
    order2->price_level = nullptr;

    quant::Order* order3 = quant::OrderMemoryPool::instance().allocate();
    order3->order_id = 3;
    order3->cl_ord_id = 103;
    order3->symbol = 0;
    order3->price = 10001;
    order3->leaves_qty = 150;
    order3->cum_qty = 0;
    order3->side = quant::OrderSide::SELL;
    order3->type = quant::OrderType::LIMIT;
    order3->status = quant::OrderStatus::NEW;
    order3->timestamp = 2;
    order3->prev = nullptr;
    order3->next = nullptr;
    order3->price_level = nullptr;

    assert(book.add_order(order2));
    assert(book.add_order(order3));
    assert(book.total_orders() == 3);
    assert(book.bid_level_count() == 2);
    assert(book.ask_level_count() == 1);
    assert(book.best_bid_price() == 10000);
    assert(book.best_ask_price() == 10001);
    printf("OK\n");

    printf("Test 3: Same price level ordering... ");
    quant::Order* order4 = quant::OrderMemoryPool::instance().allocate();
    order4->order_id = 4;
    order4->cl_ord_id = 104;
    order4->symbol = 0;
    order4->price = 10000;
    order4->leaves_qty = 300;
    order4->cum_qty = 0;
    order4->side = quant::OrderSide::BUY;
    order4->type = quant::OrderType::LIMIT;
    order4->status = quant::OrderStatus::NEW;
    order4->timestamp = 3;
    order4->prev = nullptr;
    order4->next = nullptr;
    order4->price_level = nullptr;

    assert(book.add_order(order4));
    assert(book.best_bid_qty() == 400);

    auto* level = book.best_bid_level();
    assert(level != nullptr);
    assert(level->order_count == 2);
    assert(level->head->order_id == 1);
    assert(level->tail->order_id == 4);
    printf("OK\n");

    printf("Test 4: Cancel order... ");
    assert(book.cancel_order(1));
    assert(book.total_orders() == 3);
    assert(book.best_bid_qty() == 300);

    level = book.best_bid_level();
    assert(level != nullptr);
    assert(level->order_count == 1);
    assert(level->head->order_id == 4);

    assert(!book.cancel_order(999));
    printf("OK\n");

    printf("Test 5: Modify order... ");
    assert(book.modify_order(4, 10000, 250));
    assert(book.best_bid_qty() == 250);

    quant::Order* found = book.find_order(4);
    assert(found != nullptr);
    assert(found->leaves_qty == 250);
    assert(found->cum_qty == 0);

    assert(book.modify_order(4, 10002, 250));
    assert(book.best_bid_price() == 10002);
    assert(book.best_bid_qty() == 250);
    printf("OK\n");

    printf("Test 6: Find order... ");
    found = book.find_order(2);
    assert(found != nullptr);
    assert(found->order_id == 2);
    assert(found->price == 9999);

    assert(book.find_order(999) == nullptr);
    printf("OK\n");

    printf("Test 7: Price level iteration... ");
    quant::Order* order5 = quant::OrderMemoryPool::instance().allocate();
    order5->order_id = 5;
    order5->cl_ord_id = 105;
    order5->symbol = 0;
    order5->price = 10002;
    order5->leaves_qty = 50;
    order5->cum_qty = 0;
    order5->side = quant::OrderSide::SELL;
    order5->type = quant::OrderType::LIMIT;
    order5->status = quant::OrderStatus::NEW;
    order5->timestamp = 4;
    order5->prev = nullptr;
    order5->next = nullptr;
    order5->price_level = nullptr;
    assert(book.add_order(order5));

    int ask_levels = 0;
    book.iterate_asks([&](quant::PriceLevel* level) {
        ask_levels++;
        return true;
    });
    assert(ask_levels == 2);
    printf("OK\n");

    printf("Test 8: Empty level cleanup... ");
    assert(book.cancel_order(2));
    assert(book.bid_level_count() == 1);
    assert(book.best_bid_price() == 10002);

    assert(book.cancel_order(4));
    assert(book.bid_level_count() == 0);
    assert(!book.has_bids());
    printf("OK\n");

    printf("All order book tests passed!\n\n");

    quant::OrderMemoryPool::instance().deallocate(order2);
    quant::OrderMemoryPool::instance().deallocate(order3);
    quant::OrderMemoryPool::instance().deallocate(order5);

    return 0;
}
