#pragma once

#include <atomic>
#include <thread>
#include "types.h"
#include "lock_free_ringbuffer.h"
#include "fix_codec.h"

namespace quant {

class NetworkThread {
public:
    static NetworkThread& instance() noexcept {
        static NetworkThread thread;
        return thread;
    }

    NetworkThread(const NetworkThread&) = delete;
    NetworkThread& operator=(const NetworkThread&) = delete;

    void start() noexcept;
    void stop() noexcept;

    [[nodiscard]] bool running() const noexcept {
        return running_.load(std::memory_order_acquire);
    }

    void submit_request(const OrderRequest& req) noexcept {
        while (!OrderRingBuffer<>::instance().push(req)) {
            cpu_pause();
        }
    }

private:
    NetworkThread() noexcept {
        running_.store(false, std::memory_order_release);
    }

    std::atomic<bool> running_{false};

    void run() noexcept;
};

}
