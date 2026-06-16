#pragma once

#include <cstdint>
#include <cstddef>
#include <atomic>
#include <array>
#include <new>
#include "types.h"

namespace quant {

template <typename T, size_t BlockSize = 4096>
class MemoryPool {
public:
    static_assert(BlockSize >= sizeof(T), "BlockSize too small");
    static_assert((BlockSize & (BlockSize - 1)) == 0, "BlockSize must be power of 2");

    MemoryPool() noexcept {
        for (size_t i = 0; i < kNumBlocks; ++i) {
            free_list_[i] = nullptr;
        }
        allocate_block();
    }

    MemoryPool(const MemoryPool&) = delete;
    MemoryPool& operator=(const MemoryPool&) = delete;

    ~MemoryPool() noexcept {
        for (uint8_t* block : blocks_) {
            ::operator delete(block, std::align_val_t(BlockSize));
        }
    }

    template <typename... Args>
    [[nodiscard]] T* allocate(Args&&... args) noexcept {
        if (free_list_[current_block_].load(std::memory_order_acquire) == nullptr) {
            if (current_block_ + 1 < blocks_used_.load(std::memory_order_acquire)) {
                current_block_++;
            } else {
                allocate_block();
            }
        }

        FreeNode* node = free_list_[current_block_].load(std::memory_order_acquire);
        while (node != nullptr &&
               !free_list_[current_block_].compare_exchange_weak(
                   node, node->next, std::memory_order_acq_rel, std::memory_order_acquire)) {
        }

        if (node == nullptr) [[unlikely]] {
            return nullptr;
        }

        return ::new (node) T(std::forward<Args>(args)...);
    }

    void deallocate(T* ptr) noexcept {
        if (ptr == nullptr) [[unlikely]] {
            return;
        }

        ptr->~T();
        auto* node = reinterpret_cast<FreeNode*>(ptr);

        const size_t block_idx = find_block(ptr);
        node->next = free_list_[block_idx].load(std::memory_order_acquire);
        while (!free_list_[block_idx].compare_exchange_weak(
                   node->next, node, std::memory_order_acq_rel, std::memory_order_acquire)) {
        }
    }

private:
    struct FreeNode {
        FreeNode* next;
    };

    static constexpr size_t kElementsPerBlock = BlockSize / sizeof(T);
    static constexpr size_t kNumBlocks = 1024;

    std::array<std::atomic<FreeNode*>, kNumBlocks> free_list_;
    std::array<uint8_t*, kNumBlocks> blocks_{};
    std::atomic<size_t> blocks_used_{0};
    size_t current_block_{0};

    void allocate_block() noexcept {
        const size_t idx = blocks_used_.fetch_add(1, std::memory_order_acq_rel);
        if (idx >= kNumBlocks) [[unlikely]] {
            return;
        }

        uint8_t* block = static_cast<uint8_t*>(
            ::operator new(BlockSize, std::align_val_t(BlockSize))
        );
        blocks_[idx] = block;

        FreeNode* head = reinterpret_cast<FreeNode*>(block);
        FreeNode* current = head;

        for (size_t i = 1; i < kElementsPerBlock; ++i) {
            current->next = reinterpret_cast<FreeNode*>(block + i * sizeof(T));
            current = current->next;
        }
        current->next = nullptr;

        free_list_[idx].store(head, std::memory_order_release);
    }

    [[nodiscard]] size_t find_block(const T* ptr) const noexcept {
        const auto addr = reinterpret_cast<uintptr_t>(ptr);
        for (size_t i = 0; i < blocks_used_.load(std::memory_order_acquire); ++i) {
            const auto block_addr = reinterpret_cast<uintptr_t>(blocks_[i]);
            if (addr >= block_addr && addr < block_addr + BlockSize) {
                return i;
            }
        }
        return 0;
    }
};

class OrderMemoryPool {
public:
    static OrderMemoryPool& instance() noexcept {
        static OrderMemoryPool pool;
        return pool;
    }

    [[nodiscard]] Order* allocate() noexcept {
        return pool_.allocate();
    }

    void deallocate(Order* order) noexcept {
        pool_.deallocate(order);
    }

private:
    OrderMemoryPool() = default;
    MemoryPool<Order, 65536> pool_;
};

}
