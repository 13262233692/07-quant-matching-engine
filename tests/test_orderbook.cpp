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

    printf("Test 9: Iceberg order split (visible + hidden)... ");
    fflush(stdout);
    quant::LimitOrderBook book2;

    quant::Order* iceberg1 = quant::OrderMemoryPool::instance().allocate();
    iceberg1->order_id = 10;
    iceberg1->cl_ord_id = 110;
    iceberg1->symbol = 0;
    iceberg1->price = 10000;
    iceberg1->leaves_qty = 100000;
    iceberg1->cum_qty = 0;
    iceberg1->hidden_qty = 0;
    iceberg1->max_display_qty = 1000;
    iceberg1->is_iceberg = true;
    iceberg1->side = quant::OrderSide::BUY;
    iceberg1->type = quant::OrderType::LIMIT;
    iceberg1->status = quant::OrderStatus::NEW;
    iceberg1->timestamp = 10;
    iceberg1->prev = nullptr;
    iceberg1->next = nullptr;
    iceberg1->hidden_prev = nullptr;
    iceberg1->hidden_next = nullptr;
    iceberg1->price_level = nullptr;

    assert(book2.add_order(iceberg1));
    assert(book2.total_orders() == 1);
    assert(book2.best_bid_price() == 10000);
    assert(book2.best_bid_qty() == 1000);
    assert(iceberg1->leaves_qty == 1000);
    assert(iceberg1->hidden_qty == 99000);
    assert(iceberg1->is_iceberg == true);

    auto* level2 = book2.best_bid_level();
    assert(level2 != nullptr);
    assert(level2->total_qty == 1000);
    assert(level2->hidden_total_qty == 99000);
    assert(level2->order_count == 1);
    assert(level2->hidden_order_count == 1);
    printf("OK\n");

    printf("Test 10: Iceberg replenish after visible filled... ");
    fflush(stdout);
    iceberg1->leaves_qty = 0;
    book2.remove_from_level(level2, iceberg1);
    assert(level2->total_qty == 0);
    assert(level2->hidden_total_qty == 99000);

    bool replenished = book2.replenish_iceberg(iceberg1, level2);
    assert(replenished);
    assert(iceberg1->leaves_qty == 1000);
    assert(iceberg1->hidden_qty == 98000);
    assert(level2->total_qty == 1000);
    assert(level2->hidden_total_qty == 98000);
    assert(level2->head == iceberg1);
    assert(level2->tail == iceberg1);
    printf("OK\n");

    printf("Test 11: Iceberg order goes to tail after replenish (time priority reset)... ");
    fflush(stdout);
    quant::LimitOrderBook book3;

    quant::Order* normal = quant::OrderMemoryPool::instance().allocate();
    normal->order_id = 20;
    normal->cl_ord_id = 120;
    normal->symbol = 0;
    normal->price = 10000;
    normal->leaves_qty = 500;
    normal->cum_qty = 0;
    normal->hidden_qty = 0;
    normal->max_display_qty = 0;
    normal->is_iceberg = false;
    normal->side = quant::OrderSide::BUY;
    normal->type = quant::OrderType::LIMIT;
    normal->status = quant::OrderStatus::NEW;
    normal->timestamp = 20;
    normal->prev = nullptr;
    normal->next = nullptr;
    normal->hidden_prev = nullptr;
    normal->hidden_next = nullptr;
    normal->price_level = nullptr;

    quant::Order* iceberg2 = quant::OrderMemoryPool::instance().allocate();
    iceberg2->order_id = 21;
    iceberg2->cl_ord_id = 121;
    iceberg2->symbol = 0;
    iceberg2->price = 10000;
    iceberg2->leaves_qty = 2000;
    iceberg2->cum_qty = 0;
    iceberg2->hidden_qty = 0;
    iceberg2->max_display_qty = 1000;
    iceberg2->is_iceberg = true;
    iceberg2->side = quant::OrderSide::BUY;
    iceberg2->type = quant::OrderType::LIMIT;
    iceberg2->status = quant::OrderStatus::NEW;
    iceberg2->timestamp = 21;
    iceberg2->prev = nullptr;
    iceberg2->next = nullptr;
    iceberg2->hidden_prev = nullptr;
    iceberg2->hidden_next = nullptr;
    iceberg2->price_level = nullptr;

    assert(book3.add_order(normal));
    assert(book3.add_order(iceberg2));

    auto* level3 = book3.best_bid_level();
    assert(level3->head->order_id == 20);
    assert(level3->tail->order_id == 21);
    assert(level3->total_qty == 1500);
    assert(level3->hidden_total_qty == 1000);

    iceberg2->leaves_qty = 0;
    book3.remove_from_level(level3, iceberg2);
    book3.replenish_iceberg(iceberg2, level3);

    assert(level3->head->order_id == 20);
    assert(level3->tail->order_id == 21);
    assert(iceberg2->timestamp > 21);
    printf("OK\n");

    printf("Test 12: Iceberg order cancel (both visible + hidden)... ");
    fflush(stdout);
    assert(book3.cancel_order(21));
    assert(level3->total_qty == 500);
    assert(level3->hidden_total_qty == 0);
    assert(level3->order_count == 1);
    assert(level3->hidden_order_count == 0);
    assert(iceberg2->status == quant::OrderStatus::CANCELLED);
    printf("OK\n");

    printf("Test 13: Iceberg order modify... ");
    fflush(stdout);
    quant::LimitOrderBook book4;

    quant::Order* iceberg3 = quant::OrderMemoryPool::instance().allocate();
    iceberg3->order_id = 30;
    iceberg3->cl_ord_id = 130;
    iceberg3->symbol = 0;
    iceberg3->price = 10000;
    iceberg3->leaves_qty = 5000;
    iceberg3->cum_qty = 0;
    iceberg3->hidden_qty = 0;
    iceberg3->max_display_qty = 1000;
    iceberg3->is_iceberg = true;
    iceberg3->side = quant::OrderSide::BUY;
    iceberg3->type = quant::OrderType::LIMIT;
    iceberg3->status = quant::OrderStatus::NEW;
    iceberg3->timestamp = 30;
    iceberg3->prev = nullptr;
    iceberg3->next = nullptr;
    iceberg3->hidden_prev = nullptr;
    iceberg3->hidden_next = nullptr;
    iceberg3->price_level = nullptr;

    assert(book4.add_order(iceberg3));
    auto* level4 = book4.best_bid_level();
    assert(level4->total_qty == 1000);
    assert(level4->hidden_total_qty == 4000);

    assert(book4.modify_order(30, 10000, 3000));
    assert(iceberg3->leaves_qty == 1000);
    assert(iceberg3->hidden_qty == 2000);
    assert(level4->total_qty == 1000);
    assert(level4->hidden_total_qty == 2000);

    assert(book4.modify_order(30, 10001, 6000));
    assert(book4.best_bid_price() == 10001);
    assert(iceberg3->leaves_qty == 1000);
    assert(iceberg3->hidden_qty == 5000);
    printf("OK\n");

    printf("Test 14: Multiple iceberg orders at same price... ");
    fflush(stdout);
    quant::LimitOrderBook book5;

    quant::Order* iceberg_a = quant::OrderMemoryPool::instance().allocate();
    iceberg_a->order_id = 40;
    iceberg_a->cl_ord_id = 140;
    iceberg_a->symbol = 0;
    iceberg_a->price = 10000;
    iceberg_a->leaves_qty = 10000;
    iceberg_a->cum_qty = 0;
    iceberg_a->hidden_qty = 0;
    iceberg_a->max_display_qty = 1000;
    iceberg_a->is_iceberg = true;
    iceberg_a->side = quant::OrderSide::BUY;
    iceberg_a->type = quant::OrderType::LIMIT;
    iceberg_a->status = quant::OrderStatus::NEW;
    iceberg_a->timestamp = 40;
    iceberg_a->prev = nullptr;
    iceberg_a->next = nullptr;
    iceberg_a->hidden_prev = nullptr;
    iceberg_a->hidden_next = nullptr;
    iceberg_a->price_level = nullptr;

    quant::Order* iceberg_b = quant::OrderMemoryPool::instance().allocate();
    iceberg_b->order_id = 41;
    iceberg_b->cl_ord_id = 141;
    iceberg_b->symbol = 0;
    iceberg_b->price = 10000;
    iceberg_b->leaves_qty = 20000;
    iceberg_b->cum_qty = 0;
    iceberg_b->hidden_qty = 0;
    iceberg_b->max_display_qty = 2000;
    iceberg_b->is_iceberg = true;
    iceberg_b->side = quant::OrderSide::BUY;
    iceberg_b->type = quant::OrderType::LIMIT;
    iceberg_b->status = quant::OrderStatus::NEW;
    iceberg_b->timestamp = 41;
    iceberg_b->prev = nullptr;
    iceberg_b->next = nullptr;
    iceberg_b->hidden_prev = nullptr;
    iceberg_b->hidden_next = nullptr;
    iceberg_b->price_level = nullptr;

    assert(book5.add_order(iceberg_a));
    assert(book5.add_order(iceberg_b));

    auto* level5 = book5.best_bid_level();
    assert(level5->total_qty == 3000);
    assert(level5->hidden_total_qty == 27000);
    assert(level5->order_count == 2);
    assert(level5->hidden_order_count == 2);
    assert(level5->head->order_id == 40);
    assert(level5->tail->order_id == 41);
    printf("OK\n");

    printf("All order book tests passed!\n\n");

    quant::OrderMemoryPool::instance().deallocate(order2);
    quant::OrderMemoryPool::instance().deallocate(order3);
    quant::OrderMemoryPool::instance().deallocate(order5);
    quant::OrderMemoryPool::instance().deallocate(normal);
    quant::OrderMemoryPool::instance().deallocate(iceberg2);
    quant::OrderMemoryPool::instance().deallocate(iceberg3);
    quant::OrderMemoryPool::instance().deallocate(iceberg_a);
    quant::OrderMemoryPool::instance().deallocate(iceberg_b);

    return 0;
}
