#include "context/executor.h"

namespace logger {
namespace ctx {

Executor::Executor() {
  runner_registry_        = std::make_unique<RunnerRegistry>();
  delayed_task_scheduler_ = std::make_unique<DelayedTaskScheduler>();
}

Executor::~Executor() {
  runner_registry_.reset();
  delayed_task_scheduler_.reset();
}

TaskRunnerTag Executor::AddTaskRunner(const TaskRunnerTag& tag) {
  return runner_registry_->AddTaskRunner(tag);
}

void Executor::PostTask(const TaskRunnerTag& runner_tag, Task task) {
  RunnerRegistry::TaskRunner* runner = runner_registry_->GetTaskRunner(runner_tag);
  runner->RunTask(std::move(task));
}

// ── RunnerRegistry ────────────────────────────────────────────────────────────

TaskRunnerTag Executor::RunnerRegistry::AddTaskRunner(const TaskRunnerTag& tag) {
  std::lock_guard<std::mutex> lock(mutex_);
  TaskRunnerTag actual_tag = tag;
  // 若 tag 已被占用，自动分配一个未使用的 tag
  while (runner_map_.find(actual_tag) != runner_map_.end()) {
    actual_tag = NextAvailableTag_();
  }
  TaskRunnerPtr runner = std::make_unique<ThreadPool>(1);
  runner->Start();
  runner_map_.emplace(actual_tag, std::move(runner));
  return actual_tag;
}

TaskRunnerTag Executor::RunnerRegistry::NextAvailableTag_() {
  static uint64_t index = 0;
  return ++index;
}

Executor::RunnerRegistry::TaskRunner* Executor::RunnerRegistry::GetTaskRunner(const TaskRunnerTag& tag) {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = runner_map_.find(tag);
  if (it == runner_map_.end()) {
    return nullptr;
  }
  return it->second.get();
}

// ── DelayedTaskScheduler ──────────────────────────────────────────────────────

Executor::DelayedTaskScheduler::DelayedTaskScheduler() {
  scheduler_thread_ = std::make_unique<ThreadPool>(1);
  next_repeated_task_id_.store(0);
  running_.store(false);
}

Executor::DelayedTaskScheduler::~DelayedTaskScheduler() {
  Stop();
}

bool Executor::DelayedTaskScheduler::Start() {
  if (running_) {
    return true;
  }
  running_.store(true);
  bool ret = scheduler_thread_->Start();
  scheduler_thread_->RunTask(&Executor::DelayedTaskScheduler::Run_, this);
  return ret;
}

void Executor::DelayedTaskScheduler::Stop() {
  running_.store(false);
  cond_.notify_all();
  scheduler_thread_.reset();
}

void Executor::DelayedTaskScheduler::Run_() {
  while (running_.load()) {
    std::unique_lock<std::mutex> lock(mutex_);
    if (task_queue_.empty()) {
      cond_.wait(lock);
      continue;
    }
    auto entry = task_queue_.top();
    auto remaining = entry.fire_time - std::chrono::high_resolution_clock::now();
    if (std::chrono::duration_cast<std::chrono::microseconds>(remaining).count() > 0) {
      // 未到触发时间，等待剩余时长
      cond_.wait_for(lock, remaining);
      continue;
    }
    task_queue_.pop();
    lock.unlock();
    entry.task();
  }
}

void Executor::DelayedTaskScheduler::PostDelayedTask(Task task, const std::chrono::microseconds& delta) {
  ScheduledTask entry;
  entry.fire_time   = std::chrono::high_resolution_clock::now() + delta;
  entry.task        = std::move(task);
  entry.repeated_id = 0;
  {
    std::unique_lock<std::mutex> lock(mutex_);
    task_queue_.push(entry);
    cond_.notify_all();
  }
}

RepeatedTaskId Executor::DelayedTaskScheduler::PostRepeatedTask(Task task,
                                                                 const std::chrono::microseconds& delta,
                                                                 uint64_t repeat_num) {
  RepeatedTaskId id = NextRepeatedTaskId_();
  active_repeated_task_ids_.insert(id);
  ScheduleNextRepeat_(std::move(task), delta, id, repeat_num);
  return id;
}

void Executor::DelayedTaskScheduler::CancelRepeatedTask(RepeatedTaskId task_id) {
  active_repeated_task_ids_.erase(task_id);
}

void Executor::DelayedTaskScheduler::EnqueueTask_(Task task,
                                                   std::chrono::microseconds delta,
                                                   RepeatedTaskId repeated_task_id,
                                                   uint64_t repeat_num) {
  ScheduleNextRepeat_(std::move(task), delta, repeated_task_id, repeat_num);
}

void Executor::DelayedTaskScheduler::ScheduleNextRepeat_(Task task,
                                                          const std::chrono::microseconds& delta,
                                                          RepeatedTaskId repeated_task_id,
                                                          uint64_t repeat_num) {
  // 已取消或次数耗尽则停止
  if (active_repeated_task_ids_.find(repeated_task_id) == active_repeated_task_ids_.end() ||
      repeat_num == 0) {
    return;
  }
  task();  // 立即执行本次

  // 将下一次触发封装为延迟任务入队
  Task next = std::bind(&Executor::DelayedTaskScheduler::EnqueueTask_,
                        this, std::move(task), delta, repeated_task_id, repeat_num - 1);
  ScheduledTask entry;
  entry.fire_time   = std::chrono::high_resolution_clock::now() + delta;
  entry.repeated_id = repeated_task_id;
  entry.task        = std::move(next);

  {
    std::unique_lock<std::mutex> lock(mutex_);
    task_queue_.push(entry);
    lock.unlock();
    cond_.notify_all();
  }
}

}  // namespace ctx
}  // namespace logger
