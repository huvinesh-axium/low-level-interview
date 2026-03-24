#pragma once

#include <atomic>
#include <cstddef>
#include <optional>

// Single Producer Single Consumer lock-free queue.
// Capacity must be a power of two. Usable slots = Capacity - 1.
template <typename T, std::size_t Capacity>
class LockFreeQueue {
  static_assert((Capacity & (Capacity - 1)) == 0,
                "Capacity must be a power of two");
  static_assert(Capacity > 1, "Capacity must be greater than 1");

 public:
  LockFreeQueue() : head_(0), tail_(0) {}

  LockFreeQueue(const LockFreeQueue&) = delete;
  LockFreeQueue& operator=(const LockFreeQueue&) = delete;

  // Push an element. Returns false if the queue is full.
  // Must be called from the producer thread only.
  bool push(const T& value) {
    const std::size_t tail = tail_.load(std::memory_order_relaxed);
    const std::size_t next = (tail + 1) & mask_;

    if (next == head_.load(std::memory_order_acquire)) return false;  // full

    new (&slots_[tail]) T(value);
    tail_.store(next, std::memory_order_release);
    return true;
  }

  bool push(T&& value) {
    const std::size_t tail = tail_.load(std::memory_order_relaxed);
    const std::size_t next = (tail + 1) & mask_;

    if (next == head_.load(std::memory_order_acquire)) return false;  // full

    new (&slots_[tail]) T(std::move(value));
    tail_.store(next, std::memory_order_release);
    return true;
  }

  // Pop an element. Returns std::nullopt if the queue is empty.
  // Must be called from the consumer thread only.
  std::optional<T> pop() {
    const std::size_t head = head_.load(std::memory_order_relaxed);

    if (head == tail_.load(std::memory_order_acquire))
      return std::nullopt;  // empty

    T value(std::move(reinterpret_cast<T&>(slots_[head])));
    reinterpret_cast<T&>(slots_[head]).~T();

    head_.store((head + 1) & mask_, std::memory_order_release);
    return value;
  }

  // Non-allocating pop — writes into out, returns false if empty.
  bool pop(T& out) {
    const std::size_t head = head_.load(std::memory_order_relaxed);

    if (head == tail_.load(std::memory_order_acquire)) return false;

    out = std::move(reinterpret_cast<T&>(slots_[head]));
    reinterpret_cast<T&>(slots_[head]).~T();

    head_.store((head + 1) & mask_, std::memory_order_release);
    return true;
  }

  bool empty() const {
    return head_.load(std::memory_order_acquire) ==
           tail_.load(std::memory_order_acquire);
  }

  // Approximate — may be stale by the time the caller uses it.
  std::size_t size_approx() const {
    const std::size_t head = head_.load(std::memory_order_acquire);
    const std::size_t tail = tail_.load(std::memory_order_acquire);
    return (tail - head) & mask_;
  }

  static constexpr std::size_t capacity() { return Capacity - 1; }

 private:
  static constexpr std::size_t mask_ = Capacity - 1;

  using Storage = std::aligned_storage_t<sizeof(T), alignof(T)>;

  // Separate cache lines to eliminate false sharing between producer/consumer.
  alignas(64) std::atomic<std::size_t> head_;
  alignas(64) std::atomic<std::size_t> tail_;

  Storage slots_[Capacity];
};
