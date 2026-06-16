#include "network_thread.h"
#include <random>

namespace quant {

void NetworkThread::start() noexcept {
    running_.store(true, std::memory_order_release);
    std::thread(&NetworkThread::run, this).detach();
}

void NetworkThread::stop() noexcept {
    running_.store(false, std::memory_order_release);
}

void NetworkThread::run() noexcept {
    std::mt19937 rng(42);
    std::uniform_int_distribution<int> side_dist(0, 1);
    std::uniform_int_distribution<int64_t> price_dist(9900, 10100);
    std::uniform_int_distribution<uint64_t> qty_dist(10, 1000);
    uint64_t cl_ord_id = 1;

    while (running_.load(std::memory_order_acquire)) {
        OrderRequest req{};
        req.type = OrderRequest::Type::NEW;
        req.data.new_order.cl_ord_id = cl_ord_id++;
        req.data.new_order.symbol = 0;
        req.data.new_order.price = price_dist(rng);
        req.data.new_order.qty = qty_dist(rng);
        req.data.new_order.side = (side_dist(rng) == 0) ? OrderSide::BUY : OrderSide::SELL;
        req.data.new_order.ord_type = OrderType::LIMIT;
        req.arrival_time = current_timestamp();

        submit_request(req);

        if (cl_ord_id % 1000 == 0) {
            std::this_thread::sleep_for(std::chrono::microseconds(100));
        }
    }
}

}
