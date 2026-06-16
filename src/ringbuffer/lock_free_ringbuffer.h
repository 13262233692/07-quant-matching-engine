#pragma once

#include <atomic>
#include <array>
#include <cstddef>
#include <new>
#include <thread>
#include <cassert>
#include "types.h"

namespace quant {

inline void cpu_pause() noexcept {
#if defined(_MSC_VER)
    _mm_pause();
#elif defined(__GNUC__) || defined(__clang__)
    _mm_pause();
#else
    std::this_thread::yield();
#endif
}

template <typename T, size_t Size>
class LockFreeRingBuffer {
public:
    static_assert((Size & (Size - 1)) == 0, "Size must be power of 2");
    static constexpr size_t kMask = Size - 1;
    static constexpr size_t kCacheLineSize = 64;

    LockFreeRingBuffer() noexcept {
        for (size_t i = 0; i < Size; ++i) {
            slots_[i].sequence.store(i, std::memory_order_relaxed);
        }
        enqueue_pos_.store(0, std::memory_order_relaxed);
        dequeue_pos_.store(0, std::memory_order_relaxed);
    }

    LockFreeRingBuffer(const LockFreeRingBuffer&) = delete;
    LockFreeRingBuffer& operator=(const LockFreeRingBuffer&) = delete;

    [[nodiscard]] bool try_push(const T& value) noexcept {
        Slot* slot;
        size_t pos = enqueue_pos_.load(std::memory_order_relaxed);

        for (;;) {
            slot = &slots_[pos & kMask];
            const size_t seq = slot->sequence.load(std::memory_order_acquire);

            const intptr_t diff = static_cast<intptr_t>(seq) - static_cast<intptr_t>(pos);
            if (diff == 0) {
                if (enqueue_pos_.compare_exchange_weak(
                        pos, pos + 1, std::memory_order_relaxed, std::memory_order_relaxed)) {
                    break;
                }
            } else if (diff < 0) {
                return false;
            } else {
                pos = enqueue_pos_.load(std::memory_order_relaxed);
            }
        }

        slot->data = value;
        slot->sequence.store(pos + 1, std::memory_order_release);
        return true;
    }

    [[nodiscard]] bool try_push(T&& value) noexcept {
        Slot* slot;
        size_t pos = enqueue_pos_.load(std::memory_order_relaxed);

        for (;;) {
            slot = &slots_[pos & kMask];
            const size_t seq = slot->sequence.load(std::memory_order_acquire);

            const intptr_t diff = static_cast<intptr_t>(seq) - static_cast<intptr_t>(pos);
            if (diff == 0) {
                if (enqueue_pos_.compare_exchange_weak(
                        pos, pos + 1, std::memory_order_relaxed, std::memory_order_relaxed)) {
                    break;
                }
            } else if (diff < 0) {
                return false;
            } else {
                pos = enqueue_pos_.load(std::memory_order_relaxed);
            }
        }

        slot->data = std::move(value);
        slot->sequence.store(pos + 1, std::memory_order_release);
        return true;
    }

    [[nodiscard]] bool try_pop(T& value) noexcept {
        Slot* slot;
        size_t pos = dequeue_pos_.load(std::memory_order_relaxed);

        for (;;) {
            slot = &slots_[pos & kMask];
            const size_t seq = slot->sequence.load(std::memory_order_acquire);

            const intptr_t diff = static_cast<intptr_t>(seq) - static_cast<intptr_t>(pos + 1);
            if (diff == 0) {
                if (dequeue_pos_.compare_exchange_weak(
                        pos, pos + 1, std::memory_order_relaxed, std::memory_order_relaxed)) {
                    break;
                }
            } else if (diff < 0) {
                return false;
            } else {
                pos = dequeue_pos_.load(std::memory_order_relaxed);
            }
        }

        value = std::move(slot->data);
        slot->sequence.store(pos + Size, std::memory_order_release);
        return true;
    }

    [[nodiscard]] size_t available_read() const noexcept {
        const size_t pos = dequeue_pos_.load(std::memory_order_relaxed);
        const Slot& slot = slots_[pos & kMask];
        const size_t seq = slot.sequence.load(std::memory_order_acquire);
        const intptr_t diff = static_cast<intptr_t>(seq) - static_cast<intptr_t>(pos + 1);
        return diff >= 0 ? static_cast<size_t>(diff + 1) : 0;
    }

    [[nodiscard]] size_t available_write() const noexcept {
        return Size - available_read();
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
    struct Slot {
        std::atomic<size_t> sequence{0};
        T data{};
    };

    alignas(kCacheLineSize) std::array<Slot, Size> slots_;
    alignas(kCacheLineSize) std::atomic<size_t> enqueue_pos_{0};
    alignas(kCacheLineSize) std::atomic<size_t> dequeue_pos_{0};
};

template <typename T, size_t Size>
class SPSCRingBuffer {
public:
    static_assert((Size & (Size - 1)) == 0, "Size must be power of 2");
    static constexpr size_t kMask = Size - 1;
    static constexpr size_t kCacheLineSize = 64;

    SPSCRingBuffer() noexcept {
        for (size_t i = 0; i < Size; ++i) {
            slots_[i].sequence.store(i, std::memory_order_relaxed);
        }
        producer_seq_.store(0, std::memory_order_relaxed);
        consumer_seq_.store(0, std::memory_order_relaxed);
    }

    SPSCRingBuffer(const SPSCRingBuffer&) = delete;
    SPSCRingBuffer& operator=(const SPSCRingBuffer&) = delete;

    ~SPSCRingBuffer() noexcept = default;

    [[nodiscard]] bool try_push(const T& value) noexcept {
        const size_t pos = producer_seq_.load(std::memory_order_relaxed);
        Slot& slot = slots_[pos & kMask];

        const size_t seq = slot.sequence.load(std::memory_order_acquire);
        const intptr_t diff = static_cast<intptr_t>(seq) - static_cast<intptr_t>(pos);
        if (diff < 0) {
            return false;
        }

        slot.data = value;
        slot.sequence.store(pos + 1, std::memory_order_release);
        producer_seq_.store(pos + 1, std::memory_order_release);
        return true;
    }

    [[nodiscard]] bool try_push(T&& value) noexcept {
        const size_t pos = producer_seq_.load(std::memory_order_relaxed);
        Slot& slot = slots_[pos & kMask];

        const size_t seq = slot.sequence.load(std::memory_order_acquire);
        const intptr_t diff = static_cast<intptr_t>(seq) - static_cast<intptr_t>(pos);
        if (diff < 0) {
            return false;
        }

        slot.data = std::move(value);
        slot.sequence.store(pos + 1, std::memory_order_release);
        producer_seq_.store(pos + 1, std::memory_order_release);
        return true;
    }

    [[nodiscard]] bool try_pop(T& value) noexcept {
        const size_t pos = consumer_seq_.load(std::memory_order_relaxed);
        Slot& slot = slots_[pos & kMask];

        const size_t seq = slot.sequence.load(std::memory_order_acquire);
        const intptr_t diff = static_cast<intptr_t>(seq) - static_cast<intptr_t>(pos + 1);
        if (diff < 0) {
            return false;
        }

        value = std::move(slot.data);
        slot.sequence.store(pos + Size, std::memory_order_release);
        consumer_seq_.store(pos + 1, std::memory_order_release);
        return true;
    }

    [[nodiscard]] T* front() noexcept {
        const size_t pos = consumer_seq_.load(std::memory_order_relaxed);
        Slot& slot = slots_[pos & kMask];

        const size_t seq = slot.sequence.load(std::memory_order_acquire);
        const intptr_t diff = static_cast<intptr_t>(seq) - static_cast<intptr_t>(pos + 1);
        if (diff < 0) {
            return nullptr;
        }

        return &slot.data;
    }

    void pop_commit() noexcept {
        const size_t pos = consumer_seq_.load(std::memory_order_relaxed);
        Slot& slot = slots_[pos & kMask];

        slot.sequence.store(pos + Size, std::memory_order_release);
        consumer_seq_.store(pos + 1, std::memory_order_release);
    }

    [[nodiscard]] size_t available_read() const noexcept {
        const size_t pos = consumer_seq_.load(std::memory_order_relaxed);
        const Slot& slot = slots_[pos & kMask];
        const size_t seq = slot.sequence.load(std::memory_order_acquire);
        const intptr_t diff = static_cast<intptr_t>(seq) - static_cast<intptr_t>(pos + 1);
        return diff >= 0 ? static_cast<size_t>(diff + 1) : 0;
    }

    [[nodiscard]] size_t available_write() const noexcept {
        return Size - available_read();
    }

    void spin_wait_for_data() const noexcept {
        while (available_read() == 0) {
            cpu_pause();
        }
    }

private:
    struct Slot {
        std::atomic<size_t> sequence{0};
        T data{};
    };

    alignas(kCacheLineSize) std::array<Slot, Size> slots_;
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
