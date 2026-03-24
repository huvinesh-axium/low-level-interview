#include <gtest/gtest.h>

#include <atomic>
#include <string>
#include <thread>
#include <vector>

#include "../lockfreequeue.hpp"

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

// A move-only type to verify move semantics are exercised correctly.
struct MoveOnly {
  explicit MoveOnly(int v) : value(v) {}
  MoveOnly(MoveOnly&& o) noexcept : value(o.value) { o.value = -1; }
  MoveOnly& operator=(MoveOnly&& o) noexcept {
    value = o.value;
    o.value = -1;
    return *this;
  }
  MoveOnly(const MoveOnly&) = delete;
  MoveOnly& operator=(const MoveOnly&) = delete;
  int value;
};

// ---------------------------------------------------------------------------
// Capacity / static properties
// ---------------------------------------------------------------------------

TEST(LockFreeQueueTest, CapacityIsOneLessThanTemplate) {
  LockFreeQueue<int, 8> q;
  EXPECT_EQ(q.capacity(), 7u);
}

TEST(LockFreeQueueTest, StartsEmpty) {
  LockFreeQueue<int, 4> q;
  EXPECT_TRUE(q.empty());
  EXPECT_EQ(q.size_approx(), 0u);
}

// ---------------------------------------------------------------------------
// Single-element push / pop
// ---------------------------------------------------------------------------

TEST(LockFreeQueueTest, PushThenPopReturnsValue) {
  LockFreeQueue<int, 4> q;
  ASSERT_TRUE(q.push(99));
  auto v = q.pop();
  ASSERT_TRUE(v.has_value());
  EXPECT_EQ(*v, 99);
  EXPECT_TRUE(q.empty());
}

TEST(LockFreeQueueTest, PopOnEmptyReturnsNullopt) {
  LockFreeQueue<int, 4> q;
  EXPECT_EQ(q.pop(), std::nullopt);
}

TEST(LockFreeQueueTest, PopOutParamOnEmptyReturnsFalse) {
  LockFreeQueue<int, 4> q;
  int out = 42;
  EXPECT_FALSE(q.pop(out));
  EXPECT_EQ(out, 42);  // untouched
}

TEST(LockFreeQueueTest, PopOutParamWritesValue) {
  LockFreeQueue<int, 4> q;
  ASSERT_TRUE(q.push(7));
  int out = 0;
  ASSERT_TRUE(q.pop(out));
  EXPECT_EQ(out, 7);
}

// ---------------------------------------------------------------------------
// Fill to capacity
// ---------------------------------------------------------------------------

TEST(LockFreeQueueTest, FillToCapacityAndDrain) {
  constexpr std::size_t Cap = 8;  // 7 usable slots
  LockFreeQueue<int, Cap> q;

  for (int i = 0; i < 7; ++i)
    ASSERT_TRUE(q.push(i)) << "push failed at i=" << i;

  EXPECT_FALSE(q.push(999)) << "push should fail when full";
  EXPECT_EQ(q.size_approx(), 7u);

  for (int i = 0; i < 7; ++i) {
    int out;
    ASSERT_TRUE(q.pop(out)) << "pop failed at i=" << i;
    EXPECT_EQ(out, i);
  }

  EXPECT_TRUE(q.empty());
}

TEST(LockFreeQueueTest, PushFailsWhenFull) {
  LockFreeQueue<int, 2> q;  // 1 usable slot
  EXPECT_TRUE(q.push(1));
  EXPECT_FALSE(q.push(2));
}

// ---------------------------------------------------------------------------
// FIFO ordering
// ---------------------------------------------------------------------------

TEST(LockFreeQueueTest, FifoOrder) {
  LockFreeQueue<int, 16> q;
  for (int i = 0; i < 10; ++i) ASSERT_TRUE(q.push(i));

  for (int i = 0; i < 10; ++i) {
    auto v = q.pop();
    ASSERT_TRUE(v.has_value());
    EXPECT_EQ(*v, i);
  }
}

// ---------------------------------------------------------------------------
// Wrap-around (index wraps past Capacity)
// ---------------------------------------------------------------------------

TEST(LockFreeQueueTest, IndexWrapAround) {
  LockFreeQueue<int, 4> q;  // 3 usable slots, mask = 3

  // Cycle through the buffer multiple times to exercise wrap-around.
  for (int round = 0; round < 5; ++round) {
    for (int i = 0; i < 3; ++i) ASSERT_TRUE(q.push(round * 10 + i));
    for (int i = 0; i < 3; ++i) {
      auto v = q.pop();
      ASSERT_TRUE(v.has_value());
      EXPECT_EQ(*v, round * 10 + i);
    }
    EXPECT_TRUE(q.empty());
  }
}

// ---------------------------------------------------------------------------
// size_approx
// ---------------------------------------------------------------------------

TEST(LockFreeQueueTest, SizeApprox) {
  LockFreeQueue<int, 8> q;
  EXPECT_EQ(q.size_approx(), 0u);
  q.push(1);
  EXPECT_EQ(q.size_approx(), 1u);
  q.push(2);
  EXPECT_EQ(q.size_approx(), 2u);
  int dummy;
  q.pop(dummy);
  EXPECT_EQ(q.size_approx(), 1u);
}

// ---------------------------------------------------------------------------
// Move-only types
// ---------------------------------------------------------------------------

TEST(LockFreeQueueTest, MoveOnlyType) {
  LockFreeQueue<MoveOnly, 4> q;
  ASSERT_TRUE(q.push(MoveOnly{42}));

  MoveOnly out{0};
  ASSERT_TRUE(q.pop(out));
  EXPECT_EQ(out.value, 42);
  EXPECT_TRUE(q.empty());
}

TEST(LockFreeQueueTest, MoveOnlyOptionalPop) {
  LockFreeQueue<MoveOnly, 4> q;
  ASSERT_TRUE(q.push(MoveOnly{7}));

  auto v = q.pop();
  ASSERT_TRUE(v.has_value());
  EXPECT_EQ(v->value, 7);
}

// ---------------------------------------------------------------------------
// Non-trivial type (string) — exercises destructor calls in slots
// ---------------------------------------------------------------------------

TEST(LockFreeQueueTest, StringType) {
  LockFreeQueue<std::string, 8> q;
  ASSERT_TRUE(q.push(std::string("hello")));
  ASSERT_TRUE(q.push(std::string("world")));

  auto a = q.pop();
  auto b = q.pop();
  ASSERT_TRUE(a.has_value());
  ASSERT_TRUE(b.has_value());
  EXPECT_EQ(*a, "hello");
  EXPECT_EQ(*b, "world");
  EXPECT_TRUE(q.empty());
}

// ---------------------------------------------------------------------------
// Threaded: producer/consumer integrity (sum check)
// ---------------------------------------------------------------------------

TEST(LockFreeQueueTest, ThreadedSumIntegrity) {
  constexpr int N = 500'000;
  LockFreeQueue<int, 65536> q;

  std::atomic<long long> sum_produced{0};
  std::atomic<long long> sum_consumed{0};

  std::thread producer([&] {
    for (int i = 0; i < N; ++i) {
      while (!q.push(i)) { /* spin */
      }
      sum_produced.fetch_add(i, std::memory_order_relaxed);
    }
  });

  std::thread consumer([&] {
    int received = 0;
    int val;
    while (received < N) {
      if (q.pop(val)) {
        sum_consumed.fetch_add(val, std::memory_order_relaxed);
        ++received;
      }
    }
  });

  producer.join();
  consumer.join();

  EXPECT_EQ(sum_produced.load(), sum_consumed.load());
  EXPECT_TRUE(q.empty());
}

// ---------------------------------------------------------------------------
// Threaded: FIFO ordering preserved across threads
// ---------------------------------------------------------------------------

TEST(LockFreeQueueTest, ThreadedFifoOrder) {
  constexpr int N = 100'000;
  LockFreeQueue<int, 4096> q;

  std::vector<int> received;
  received.reserve(N);

  std::thread producer([&] {
    for (int i = 0; i < N; ++i)
      while (!q.push(i)) { /* spin */
      }
  });

  std::thread consumer([&] {
    int val;
    while (static_cast<int>(received.size()) < N) {
      if (q.pop(val)) received.push_back(val);
    }
  });

  producer.join();
  consumer.join();

  ASSERT_EQ(static_cast<int>(received.size()), N);
  for (int i = 0; i < N; ++i)
    EXPECT_EQ(received[i], i) << "ordering broken at index " << i;
}
