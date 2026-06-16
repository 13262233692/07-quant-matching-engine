#include <cstdio>
#include <atomic>
#include <csignal>
#include <thread>
#include <chrono>
#include "types.h"
#include "memory_pool.h"
#include "lock_free_ringbuffer.h"
#include "fix_codec.h"
#include "limit_order_book.h"
#include "matching_engine.h"
#include "network_thread.h"

std::atomic<bool> g_running{true};

void signal_handler(int) {
    g_running.store(false, std::memory_order_release);
}

int main() {
    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);

    printf("=== High-Performance Quant Matching Engine ===\n");
    printf("Starting up...\n");

    auto& matching_thread = quant::MatchingThread::instance();
    auto& network_thread = quant::NetworkThread::instance();

    matching_thread.start();
    network_thread.start();

    printf("Engine started. Press Ctrl+C to stop.\n");

    auto& engine = quant::MatchingEngine::instance();

    while (g_running.load(std::memory_order_acquire)) {
        const auto orders = engine.total_orders_processed();
        const auto trades = engine.total_trades();

        printf("\rOrders: %llu | Trades: %llu",
               static_cast<unsigned long long>(orders),
               static_cast<unsigned long long>(trades));
        fflush(stdout);

        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    printf("\n\nShutting down...\n");

    network_thread.stop();
    matching_thread.stop();

    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    printf("Final Stats:\n");
    printf("  Total Orders Processed: %llu\n",
           static_cast<unsigned long long>(engine.total_orders_processed()));
    printf("  Total Trades Executed: %llu\n",
           static_cast<unsigned long long>(engine.total_trades()));

    printf("Shutdown complete.\n");
    return 0;
}
