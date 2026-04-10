#pragma once

/**
 * @file LockFreeQueue.hpp
 * @brief Lock-free work-stealing deque implementation.
 *
 * Implements Chase-Lev work-stealing deque for efficient task distribution.
 * - Owner thread: push/pop from bottom (LIFO, cache-friendly)
 * - Thief threads: steal from top (FIFO)
 */

#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>


namespace scheduler {

/**
 * @class LockFreeQueue
 * @brief Chase-Lev work-stealing deque.
 *
 * Single-producer, multi-consumer lock-free queue.
 * Thread-safety:
 * - push() and pop() are called only by the owner thread
 * - steal() can be called from any thread
 */
template <typename T> class LockFreeQueue {
public:
  explicit LockFreeQueue(size_t capacity = 1024)
      : buffer_(std::make_unique<std::atomic<T *>[]>(capacity)),
        capacity_(capacity), mask_(capacity - 1), top_(0), bottom_(0) {
    // Capacity must be power of 2 for efficient masking
    if ((capacity & (capacity - 1)) != 0) {
      throw std::invalid_argument("Capacity must be a power of 2");
    }

    // Initialize buffer to nullptr
    for (size_t i = 0; i < capacity_; ++i) {
      buffer_[i].store(nullptr, std::memory_order_relaxed);
    }
  }

  ~LockFreeQueue() {
    // Clean up remaining items
    while (pop().has_value()) {
    }
  }

  // Non-copyable, non-movable due to atomics
  LockFreeQueue(const LockFreeQueue &) = delete;
  LockFreeQueue &operator=(const LockFreeQueue &) = delete;
  LockFreeQueue(LockFreeQueue &&) = delete;
  LockFreeQueue &operator=(LockFreeQueue &&) = delete;

  /**
   * @brief Pushes an item onto the bottom of the queue.
   * @param item The item to push (takes ownership)
   * @return true if successful, false if queue is full
   * @note Only the owner thread should call this
   */
  bool push(T *item) noexcept {
    const auto b = bottom_.load(std::memory_order_relaxed);
    const auto t = top_.load(std::memory_order_acquire);

    // Check if full
    if (b - t >= capacity_) {
      return false;
    }

    buffer_[b & mask_].store(item, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    bottom_.store(b + 1, std::memory_order_relaxed);

    return true;
  }

  /**
   * @brief Pops an item from the bottom of the queue.
   * @return The item if available, nullopt otherwise
   * @note Only the owner thread should call this
   */
  [[nodiscard]] std::optional<T *> pop() noexcept {
    auto b = bottom_.load(std::memory_order_relaxed);
    if (b == 0) {
      return std::nullopt;
    }

    b = b - 1;
    bottom_.store(b, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_seq_cst);

    const auto t = top_.load(std::memory_order_relaxed);

    if (t > b) {
      // Queue is empty
      bottom_.store(t, std::memory_order_relaxed);
      return std::nullopt;
    }

    T *item = buffer_[b & mask_].load(std::memory_order_relaxed);

    if (t == b) {
      // Last item - may race with steal
      if (!top_.compare_exchange_strong(const_cast<int64_t &>(t), t + 1,
                                        std::memory_order_seq_cst,
                                        std::memory_order_relaxed)) {
        // Lost race - item was stolen
        bottom_.store(t + 1, std::memory_order_relaxed);
        return std::nullopt;
      }
      bottom_.store(t + 1, std::memory_order_relaxed);
    }

    return item;
  }

  /**
   * @brief Steals an item from the top of the queue.
   * @return The item if available, nullopt otherwise
   * @note Can be called from any thread
   */
  [[nodiscard]] std::optional<T *> steal() noexcept {
    auto t = top_.load(std::memory_order_acquire);
    std::atomic_thread_fence(std::memory_order_seq_cst);
    const auto b = bottom_.load(std::memory_order_acquire);

    if (t >= b) {
      // Queue is empty
      return std::nullopt;
    }

    T *item = buffer_[t & mask_].load(std::memory_order_relaxed);

    if (!top_.compare_exchange_strong(t, t + 1, std::memory_order_seq_cst,
                                      std::memory_order_relaxed)) {
      // Lost race - another thief got it
      return std::nullopt;
    }

    return item;
  }

  /**
   * @brief Returns the approximate size of the queue.
   * @note This is not linearizable - size may change
   */
  [[nodiscard]] size_t size() const noexcept {
    const auto b = bottom_.load(std::memory_order_relaxed);
    const auto t = top_.load(std::memory_order_relaxed);
    return (b > t) ? (b - t) : 0;
  }

  /**
   * @brief Returns true if the queue appears empty.
   * @note This is not linearizable
   */
  [[nodiscard]] bool empty() const noexcept { return size() == 0; }

  /**
   * @brief Returns the queue capacity.
   */
  [[nodiscard]] size_t capacity() const noexcept { return capacity_; }

private:
  std::unique_ptr<std::atomic<T *>[]> buffer_;
  const size_t capacity_;
  const size_t mask_;

  // Cache line padding to prevent false sharing
  alignas(64) std::atomic<int64_t> top_;
  alignas(64) std::atomic<int64_t> bottom_;
};

/**
 * @class MPMCQueue
 * @brief Multi-producer, multi-consumer bounded queue.
 *
 * Uses a circular buffer with atomic head/tail pointers.
 * Suitable for the global work queue.
 */
template <typename T> class MPMCQueue {
public:
  explicit MPMCQueue(size_t capacity = 4096)
      : buffer_(capacity), capacity_(capacity), head_(0), tail_(0) {
    for (size_t i = 0; i < capacity; ++i) {
      buffer_[i].sequence.store(i, std::memory_order_relaxed);
    }
  }

  ~MPMCQueue() = default;

  MPMCQueue(const MPMCQueue &) = delete;
  MPMCQueue &operator=(const MPMCQueue &) = delete;

  /**
   * @brief Attempts to enqueue an item.
   * @param item The item to enqueue
   * @return true if successful, false if full
   */
  bool try_push(T item) {
    Cell *cell;
    auto pos = tail_.load(std::memory_order_relaxed);

    for (;;) {
      cell = &buffer_[pos % capacity_];
      const auto seq = cell->sequence.load(std::memory_order_acquire);
      const auto diff = static_cast<intptr_t>(seq) - static_cast<intptr_t>(pos);

      if (diff == 0) {
        // Cell is empty, try to claim it
        if (tail_.compare_exchange_weak(pos, pos + 1, std::memory_order_relaxed,
                                        std::memory_order_relaxed)) {
          break;
        }
      } else if (diff < 0) {
        // Queue is full
        return false;
      } else {
        // Another producer took this slot, retry
        pos = tail_.load(std::memory_order_relaxed);
      }
    }

    cell->data = std::move(item);
    cell->sequence.store(pos + 1, std::memory_order_release);
    return true;
  }

  /**
   * @brief Attempts to dequeue an item.
   * @param item Output parameter for the dequeued item
   * @return true if successful, false if empty
   */
  bool try_pop(T &item) {
    Cell *cell;
    auto pos = head_.load(std::memory_order_relaxed);

    for (;;) {
      cell = &buffer_[pos % capacity_];
      const auto seq = cell->sequence.load(std::memory_order_acquire);
      const auto diff =
          static_cast<intptr_t>(seq) - static_cast<intptr_t>(pos + 1);

      if (diff == 0) {
        // Cell has data, try to claim it
        if (head_.compare_exchange_weak(pos, pos + 1, std::memory_order_relaxed,
                                        std::memory_order_relaxed)) {
          break;
        }
      } else if (diff < 0) {
        // Queue is empty
        return false;
      } else {
        // Another consumer took this slot, retry
        pos = head_.load(std::memory_order_relaxed);
      }
    }

    item = std::move(cell->data);
    cell->sequence.store(pos + capacity_, std::memory_order_release);
    return true;
  }

  [[nodiscard]] bool empty() const noexcept {
    const auto h = head_.load(std::memory_order_relaxed);
    const auto t = tail_.load(std::memory_order_relaxed);
    return h >= t;
  }

  [[nodiscard]] size_t size() const noexcept {
    const auto h = head_.load(std::memory_order_relaxed);
    const auto t = tail_.load(std::memory_order_relaxed);
    return (t > h) ? (t - h) : 0;
  }

private:
  struct Cell {
    std::atomic<size_t> sequence;
    T data;
  };

  std::vector<Cell> buffer_;
  const size_t capacity_;

  alignas(64) std::atomic<size_t> head_;
  alignas(64) std::atomic<size_t> tail_;
};

} // namespace scheduler
