/**
 * @file test_thread_pool.cc
 * @brief ThreadPool 和 Executor（Strand）单元测试
 */
#include <gtest/gtest.h>
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>
#include <vector>

#include "context/context.h"
#include "context/thread_pool.h"

using namespace std::chrono_literals;

TEST(ThreadPoolTest, TaskIsExecuted) {
  logger::ctx::ThreadPool pool(1);
  pool.Start();

  std::atomic<bool> executed{false};
  auto fut = pool.RunRetTask([&]() { executed.store(true); });
  ASSERT_NE(fut, nullptr);
  fut->wait();

  EXPECT_TRUE(executed.load());
  pool.Stop();
}

TEST(ThreadPoolTest, MultipleTasksAllExecuted) {
  logger::ctx::ThreadPool pool(2);
  pool.Start();

  std::atomic<int> counter{0};
  std::vector<std::shared_ptr<std::future<void>>> futs;
  for (int i = 0; i < 10; ++i) {
    futs.push_back(pool.RunRetTask([&]() { counter.fetch_add(1); }));
  }
  for (auto& f : futs) f->wait();

  EXPECT_EQ(counter.load(), 10);
  pool.Stop();
}

// Strand：同一 tag 的任务串行执行，不会乱序
TEST(ExecutorTest, SameTagTasksExecuteInOrder) {
  auto* ctx = logger::ctx::Context::GetInstance();
  auto tag = ctx->NewTaskRunner(9001);

  std::mutex mu;
  std::vector<int> order;

  for (int i = 0; i < 5; ++i) {
    // 避免 MSVC 宏参数解析问题，直接调用 EXECUTOR->PostTask
    auto task = [&mu, &order, i]() {
      std::lock_guard<std::mutex> lock(mu);
      order.push_back(i);
    };
    EXECUTOR->PostTask(tag, task);
  }
  WAIT_TASK_IDLE(tag);

  ASSERT_EQ(order.size(), 5u);
  for (int i = 0; i < 5; ++i) {
    EXPECT_EQ(order[i], i);
  }
}

TEST(ExecutorTest, DelayedTaskFiresAfterDelay) {
  auto* ctx = logger::ctx::Context::GetInstance();
  auto tag = ctx->NewTaskRunner(9002);

  std::atomic<bool> fired{false};
  auto start = std::chrono::steady_clock::now();

  auto cb = [&fired]() { fired.store(true); };
  EXECUTOR->PostDelayedTask(tag, cb, 50ms);

  for (int i = 0; i < 50 && !fired.load(); ++i) {
    std::this_thread::sleep_for(10ms);
  }

  auto elapsed = std::chrono::steady_clock::now() - start;
  EXPECT_TRUE(fired.load());
  EXPECT_GE(std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count(), 40);
}
