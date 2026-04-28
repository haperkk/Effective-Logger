#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

namespace logger {
namespace ctx {

/**
 * @brief 固定大小线程池，支持提交无返回值任务和带返回值任务。
 *
 * 线程数在构造时确定，Start() 后开始消费任务队列，Stop() 后拒绝新任务并等待线程退出。
 * 单线程实例（thread_count=1）可用作 Strand，保证任务串行执行。
 */
class ThreadPool {
 public:
  /** @brief 构造线程池，指定工作线程数量。 */
  explicit ThreadPool(uint32_t thread_count) {
    this->is_available_.store(false);
    this->is_shutdown_.store(false);
    this->thread_count_ = thread_count;
  }

  ThreadPool(const ThreadPool& other) = delete;
  ThreadPool& operator=(const ThreadPool& other) = delete;

  ~ThreadPool() { Stop(); }

  /** @brief 启动所有工作线程，开始消费任务队列。 */
  bool Start();

  /** @brief 停止线程池，等待所有工作线程退出。 */
  void Stop();

  /** @brief 提交无返回值任务（fire-and-forget）。 */
  template <typename F, typename... Args>
  void RunTask(F&& f, Args&&... args) {
    if (this->is_shutdown_.load() || !this->is_available_.load()) {
      return;
    }

    auto task = std::bind(std::forward<F>(f), std::forward<Args>(args)...);
    {
      std::lock_guard<std::mutex> lock(this->task_mutex_);
      this->tasks_.emplace([task]() { task(); });
    }

    this->task_cv_.notify_all();
  }

  /** @brief 提交带返回值任务，返回 shared_ptr<future> 供调用方等待结果。 */
  template <typename F, typename... Args>
  auto RunRetTask(F&& f, Args&&... args) -> std::shared_ptr<std::future<std::result_of_t<F(Args...)>>> {
    if (this->is_shutdown_.load() || !this->is_available_.load()) {
      return nullptr;
    }

    using return_type = std::result_of_t<F(Args...)>;
    auto task =
        std::make_shared<std::packaged_task<return_type()>>(std::bind(std::forward<F>(f), std::forward<Args>(args)...));

    std::future<return_type> res = task->get_future();
    {
      std::lock_guard<std::mutex> lock(this->task_mutex_);
      this->tasks_.emplace([task]() { (*task)(); });
    }

    this->task_cv_.notify_all();
    return std::make_shared<std::future<std::result_of_t<F(Args...)>>>(std::move(res));
  }

 private:
  void AddThread();

 private:
  using ThreadPtr = std::shared_ptr<std::thread>;
  using Task = std::function<void()>;

  /** @brief 工作线程描述符，持有线程对象并在析构时 join。 */
  struct WorkerThread {
    WorkerThread() = default;
    ~WorkerThread();

    ThreadPtr ptr{nullptr};
  };

  using WorkerThreadPtr = std::shared_ptr<WorkerThread>;

 private:
  std::vector<WorkerThreadPtr> worker_threads_;  ///< 所有工作线程
  std::queue<Task>             tasks_;            ///< 待执行任务队列

  std::mutex              task_mutex_;   ///< 保护 tasks_
  std::condition_variable task_cv_;      ///< 任务到达通知

  std::atomic<uint32_t> thread_count_;   ///< 工作线程数
  std::atomic<bool>     is_shutdown_;    ///< 是否已停止
  std::atomic<bool>     is_available_;   ///< 是否可接受新任务
};

}  // namespace ctx
}  // namespace logger
