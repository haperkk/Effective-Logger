#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include "context/thread_pool.h"

namespace logger {
namespace ctx {

using Task          = std::function<void(void)>;
using TaskRunnerTag = uint64_t;   ///< Strand 标识符，同一 tag 的任务串行执行
using RepeatedTaskId = uint64_t;  ///< 周期任务 ID，用于取消

/**
 * @brief 任务调度器，提供 Strand 语义和延迟/周期任务能力。
 *
 * 核心设计：
 *   - 每个 TaskRunnerTag 对应一个单线程 ThreadPool（即 Strand）。
 *   - 同一 tag 的任务串行执行，不同 tag 的任务并行执行。
 *   - 通过 DelayedTaskScheduler 支持延迟和周期任务，到期后投递到目标 Strand。
 */
class Executor {
 private:
  /**
   * @brief 延迟/周期任务调度器。
   *
   * 内部维护一个按触发时间排序的优先队列，单独线程轮询到期任务，
   * 到期后将任务投递到目标 Strand（而非直接执行），保持线程模型清晰。
   */
  class DelayedTaskScheduler {
   public:
    /** @brief 调度队列中的一个条目。 */
    struct ScheduledTask {
      std::chrono::time_point<std::chrono::high_resolution_clock> fire_time;
      Task task;
      RepeatedTaskId repeated_id;

      // 最小堆：fire_time 最小的优先出队
      bool operator<(const ScheduledTask& b) const { return fire_time > b.fire_time; }
    };

   public:
    DelayedTaskScheduler();
    ~DelayedTaskScheduler();

    DelayedTaskScheduler(const DelayedTaskScheduler&) = delete;
    DelayedTaskScheduler& operator=(const DelayedTaskScheduler&) = delete;

    bool Start();
    void Stop();

    /** @brief 在 delta 后触发一次性任务。 */
    void PostDelayedTask(Task task, const std::chrono::microseconds& delta);

    /**
     * @brief 注册周期任务，每隔 delta 触发一次，共触发 repeat_num 次。
     * @return 周期任务 ID，可用于 CancelRepeatedTask
     */
    RepeatedTaskId PostRepeatedTask(Task task,
                                    const std::chrono::microseconds& delta,
                                    uint64_t repeat_num);

    /** @brief 取消指定周期任务（下次到期时不再触发）。 */
    void CancelRepeatedTask(RepeatedTaskId task_id);

   private:
    void Run_();

    void ScheduleNextRepeat_(Task task,
                             const std::chrono::microseconds& delta,
                             RepeatedTaskId repeated_task_id,
                             uint64_t repeat_num);

    void EnqueueTask_(Task task,
                      std::chrono::microseconds delta,
                      RepeatedTaskId repeated_task_id,
                      uint64_t repeat_num);

    RepeatedTaskId NextRepeatedTaskId_() { return next_repeated_task_id_++; }

   private:
    std::priority_queue<ScheduledTask> task_queue_;
    std::mutex mutex_;
    std::condition_variable cond_;
    std::atomic<bool> running_;
    std::unique_ptr<ThreadPool> scheduler_thread_;

    std::atomic<RepeatedTaskId> next_repeated_task_id_;
    std::unordered_set<RepeatedTaskId> active_repeated_task_ids_;  ///< 未取消的周期任务 ID 集合
  };

  /**
   * @brief Strand 注册表，管理 TaskRunnerTag → ThreadPool 的映射。
   *
   * 每个 tag 对应一个单线程 ThreadPool，保证同 tag 任务串行执行。
   */
  class RunnerRegistry {
   public:
    RunnerRegistry() = default;
    ~RunnerRegistry() = default;

    RunnerRegistry(const RunnerRegistry&) = delete;
    RunnerRegistry& operator=(const RunnerRegistry&) = delete;

    /** @brief 注册一个新的 Strand，返回实际使用的 tag（若冲突则自动分配新 tag）。 */
    TaskRunnerTag AddTaskRunner(const TaskRunnerTag& tag);

   private:
    using TaskRunner    = ThreadPool;
    using TaskRunnerPtr = std::unique_ptr<TaskRunner>;
    friend class Executor;

   private:
    TaskRunner* GetTaskRunner(const TaskRunnerTag& tag);
    TaskRunnerTag NextAvailableTag_();

   private:
    std::unordered_map<TaskRunnerTag, TaskRunnerPtr> runner_map_;  ///< tag → Strand 映射
    std::mutex mutex_;
  };

 public:
  Executor();
  ~Executor();

  Executor(const Executor&) = delete;
  Executor& operator=(const Executor&) = delete;

  /** @brief 注册一个新的 Strand，返回实际 tag。 */
  TaskRunnerTag AddTaskRunner(const TaskRunnerTag& tag);

  /** @brief 向指定 Strand 投递任务（异步，立即返回）。 */
  void PostTask(const TaskRunnerTag& runner_tag, Task task);

  /** @brief 在 delta 后向指定 Strand 投递一次性任务。 */
  template <typename R, typename P>
  void PostDelayedTask(const TaskRunnerTag& runner_tag,
                       Task task,
                       const std::chrono::duration<R, P>& delta) {
    // 到期后将任务投递到目标 Strand，而非在 timer 线程直接执行
    Task wrapper = std::bind(&Executor::PostTask, this, runner_tag, std::move(task));
    delayed_task_scheduler_->Start();
    delayed_task_scheduler_->PostDelayedTask(
        std::move(wrapper),
        std::chrono::duration_cast<std::chrono::microseconds>(delta));
  }

  /** @brief 注册周期任务，每隔 delta 向指定 Strand 投递一次，共 repeat_num 次。 */
  template <typename R, typename P>
  RepeatedTaskId PostRepeatedTask(const TaskRunnerTag& runner_tag,
                                  Task task,
                                  const std::chrono::duration<R, P>& delta,
                                  uint64_t repeat_num) {
    Task wrapper = std::bind(&Executor::PostTask, this, runner_tag, std::move(task));
    delayed_task_scheduler_->Start();
    return delayed_task_scheduler_->PostRepeatedTask(
        std::move(wrapper),
        std::chrono::duration_cast<std::chrono::microseconds>(delta),
        repeat_num);
  }

  void CancelRepeatedTask(RepeatedTaskId task_id) {
    delayed_task_scheduler_->CancelRepeatedTask(task_id);
  }

  /** @brief 向指定 Strand 投递任务并返回 future，可用于等待任务完成。 */
  template <typename F, typename... Args>
  auto PostTaskAndGetResult(const TaskRunnerTag& runner_tag, F&& f, Args&&... args)
      -> std::shared_ptr<std::future<std::result_of_t<F(Args...)>>> {
    RunnerRegistry::TaskRunner* runner = runner_registry_->GetTaskRunner(runner_tag);
    return runner->RunRetTask(std::forward<F>(f), std::forward<Args>(args)...);
  }

 private:
  std::unique_ptr<RunnerRegistry>        runner_registry_;         ///< Strand 注册表
  std::unique_ptr<DelayedTaskScheduler>  delayed_task_scheduler_;  ///< 延迟/周期任务调度器
};

}  // namespace ctx
}  // namespace logger
