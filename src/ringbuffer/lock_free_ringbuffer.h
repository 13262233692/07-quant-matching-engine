#pragma once

#include <atomic>
#include <array>
#include <cstddef>
#include <new>
#include <thread>
#include "types.h"

#if defined(_MSC_VER)
#include <intrin.h>
#elif defined(__GNUC__) || defined(__clang__)
#include <xmmintrin.h>
#endif

namespace quant {

inline void cpu_pause() noexcept {
    std::this_thread::yield();
}

template <typename T, size_t Size>
class LockFreeRingBuffer {
public:
    static_assert((Size & (Size - 1)) == 0, "Size must be power of 2");
    static constexpr size_t kMask = Size - 1;
    static constexpr size_t kCacheLineSize = 64;

    LockFreeRingBuffer() noexcept {
        producer_seq_.store(0, std::memory_order_release);
        consumer_seq_.store(0, std::memory_order_release);
    }

    LockFreeRingBuffer(const LockFreeRingBuffer&) = delete;
    LockFreeRingBuffer& operator=(const LockFreeRingBuffer&) = delete;

    ~LockFreeRingBuffer() noexcept = default;

    [[nodiscard]] bool try_push(const T& value) noexcept {
        const size_t prod = producer_seq_.load(std::memory_order_acquire);
        const size_t cons = consumer_seq_.load(std::memory_order_acquire);

        if (prod - cons >= Size) {
            return false;
        }

        buffer_[prod & kMask] = value;
        producer_seq_.store(prod + 1, std::memory_order_release);
        return true;
    }

    [[nodiscard]] bool try_push(T&& value) noexcept {
        const size_t prod = producer_seq_.load(std::memory_order_acquire);
        const size_t cons = consumer_seq_.load(std::memory_order_acquire);

        if (prod - cons >= Size) {
            return false;
        }

        buffer_[prod & kMask] = std::move(value);
        producer_seq_.store(prod + 1, std::memory_order_release);
        return true;
    }

    [[nodiscard]] bool try_pop(T& value) noexcept {
        const size_t cons = consumer_seq_.load(std::memory_order_acquire);
        const size_t prod = producer_seq_.load(std::memory_order_acquire);

        if (prod == cons) {
            return false;
        }

        value = std::move(buffer_[cons & kMask]);
        consumer_seq_.store(cons + 1, std::memory_order_release);
        return true;
    }

    [[nodiscard]] size_t available_read() const noexcept {
        const size_t prod = producer_seq_.load(std::memory_order_acquire);
        const size_t cons = consumer_seq_.load(std::memory_order_acquire);
        return prod - cons;
    }

    [[nodiscard]] size_t available_write() const noexcept {
        const size_t prod = producer_seq_.load(std::memory_order_acquire);
        const size_t cons = consumer_seq_.load(std::memory_order_acquire);
        return Size - (prod - cons);
    }

    void spin_wait_for_data() const noexcept {
        while (available_read() == 0) {
            cpu_pause();
        }
    }

    void spin_wait_for_space() const noexcept {
        while (available_write() == 0) {
            cpu_pause();
        }
    }

private:
    alignas(kCacheLineSize) std::array<T, Size> buffer_;
    alignas(kCacheLineSize) std::atomic<size_t> producer_seq_{0};
    alignas(kCacheLineSize) std::atomic<size_t> consumer_seq_{0};
};

template <typename T, size_t Size>
class SPSCRingBuffer {
public:
    static_assert((Size & (Size - 1)) == 0, "Size must be power of 2");
    static constexpr size_t kMask = Size - 1;
    static constexpr size_t kCacheLineSize = 64;

    SPSCRingBuffer() noexcept {
        producer_seq_.store(0, std::memory_order_relaxed);
        consumer_seq_.store(0, std::memory_order_relaxed);
    }

    SPSCRingBuffer(const SPSCRingBuffer&) = delete;
    SPSCRingBuffer& operator=(const SPSCRingBuffer&) = delete;

    ~SPSCRingBuffer() noexcept = default;

    [[nodiscard]] bool try_push(const T& value) noexcept {
        const size_t prod = producer_seq_.load(std::memory_order_relaxed);
        const size_t cons = consumer_seq_.load(std::memory_order_acquire);

        if (prod - cons >= Size) {
            return false;
        }

        buffer_[prod & kMask] = value;
        producer_seq_.store(prod + 1, std::memory_order_release);
        return true;
    }

    [[nodiscard]] bool try_push(T&& value) noexcept {
        const size_t prod = producer_seq_.load(std::memory_order_relaxed);
        const size_t cons = consumer_seq_.load(std::memory_order_acquire);

        if (prod - cons >= Size) {
            return false;
        }

        buffer_[prod & kMask] = std::move(value);
        producer_seq_.store(prod + 1, std::memory_order_release);
        return true;
    }

    [[nodiscard]] bool try_pop(T& value) noexcept {
        const size_t cons = consumer_seq_.load(std::memory_order_relaxed);
        const size_t prod = producer_seq_.load(std::memory_order_acquire);

        if (prod == cons) {
            return false;
        }

        value = std::move(buffer_[cons & kMask]);
        consumer_seq_.store(cons + 1, std::memory_order_release);
        return true;
    }

    [[nodiscard]] size_t available_read() const noexcept {
        const size_t prod = producer_seq_.load(std::memory_order_acquire);
        const size_t cons = consumer_seq_.load(std::memory_order_relaxed);
        return prod - cons;
    }

    [[nodiscard]] size_t available_write() const noexcept {
        const size_t prod = producer_seq_.load(std::memory_order_relaxed);
        const size_t cons = consumer_seq_.load(std::memory_order_acquire);
        return Size - (prod - cons);
    }

    [[nodiscard]] T* front() noexcept {
        const size_t cons = consumer_seq_.load(std::memory_order_relaxed);
        return &buffer_[cons & kMask];
    }

    void pop_commit() noexcept {
        const size_t cons = consumer_seq_.load(std::memory_order_relaxed);
        consumer_seq_.store(cons + 1, std::memory_order_release);
    }

    void spin_wait_for_data() const noexcept {
        while (available_read() == 0) {
            cpu_pause();
        }
    }

private:
    alignas(kCacheLineSize) std::array<T, Size> buffer_;
    alignas(kCacheLineSize) std::atomic<size_t> producer_seq_{0};
    alignas(kCacheLineSize) std::atomic<size_t> consumer_seq_{0};
};

template <size_t BufferSize = 65536>
class OrderRingBuffer {
public:
    static OrderRingBuffer& instance() noexcept {
        static OrderRingBuffer buffer;
        return buffer;
    }

    [[nodiscard]] bool push(const OrderRequest& req) noexcept {
        return ring_buffer_.try_push(req);
    }

    [[nodiscard]] bool pop(OrderRequest& req) noexcept {
        return ring_buffer_.try_pop(req);
    }

    OrderRingBuffer() = default;

    [[nodiscard]] SPSCRingBuffer<OrderRequest, BufferSize>& buffer() noexcept {
        return ring_buffer_;
    }

private:
    SPSCRingBuffer<OrderRequest, BufferSize> ring_buffer_;
};

}
