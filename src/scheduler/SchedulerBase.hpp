#pragma once

/**
 * @file SchedulerBase.hpp
 * @brief Base implementation for task schedulers.
 */

#include "../core/DAGResolver.hpp"
#include "../core/Logger.hpp"
#include "../core/Metrics.hpp"
#include "../resources/ResourceManager.hpp"
#include "../threadpool/ThreadPool.hpp"
#include "IScheduler.hpp"

#include <condition_variable>
#include <mutex>
#include <queue>
#include <unordered_map>

namespace scheduler {

/**
 * @class SchedulerBase
 * @brief Abstract base class providing common scheduler functionality.
 */
class SchedulerBase : public IScheduler {
public:
  explicit SchedulerBase(
      size_t numThreads = std::thread::hardware_concurrency(),
      std::shared_ptr<IResourceManager> resourceManager = nullptr)
      : threadPool_(numThreads, 4096, resourceManager),
        resourceManager_(std::move(resourceManager)), running_(false),
        pendingCount_(0) {}

  ~SchedulerBase() override { stop(false); }

  void start() override {
    if (running_.exchange(true)) {
      return;
    }

    LOG_INFO("Starting scheduler: {}", getName().c_str());
    threadPool_.start();

    schedulerThread_ = std::jthread(
        [this](std::stop_token stopToken) { schedulerLoop(stopToken); });
  }

  void stop(bool waitForCompletion = true) override {
    if (!running_.exchange(false)) {
      return;
    }

    LOG_INFO("Stopping scheduler: {}", getName().c_str());

    if (waitForCompletion) {
      waitForAll(std::chrono::milliseconds::max());
    }

    if (schedulerThread_.joinable()) {
      schedulerThread_.request_stop();
      taskReady_.notify_all();
      schedulerThread_.join();
    }

    threadPool_.stop();
  }

  [[nodiscard]] bool isRunning() const noexcept override {
    return running_.load(std::memory_order_acquire);
  }

  bool submit(TaskPtr task) override {
    if (!running_.load(std::memory_order_acquire)) {
      LOG_WARNING("Cannot submit to stopped scheduler");
      return false;
    }

    if (!task) {
      return false;
    }

    {
      std::lock_guard lock(mutex_);

      try {
        dagResolver_.registerTask(task);
      } catch (const std::exception &e) {
        LOG_ERROR("Failed to register task: {}", e.what());
        return false;
      }

      addTaskToQueue(task);
      pendingCount_.fetch_add(1, std::memory_order_relaxed);
      allTasks_[task->getId()] = task;
    }

    Metrics::instance().taskSubmitted();
    taskReady_.notify_one();

    LOG_DEBUG("Submitted task: {} (priority: {}, deps: {})",
              task->getName().c_str(), task->getPriority(),
              task->getDependencies().size());

    return true;
  }

  [[nodiscard]] SchedulerStats getStats() const override {
    return Metrics::instance().getStats();
  }

  bool waitForAll(std::chrono::milliseconds timeout =
                      std::chrono::milliseconds::max()) override {
    const auto deadline = Clock::now() + timeout;

    std::unique_lock lock(mutex_);
    return completionCv_.wait_until(lock, deadline, [this] {
      return pendingCount_.load(std::memory_order_acquire) == 0;
    });
  }

  bool cancelTask(TaskId taskId) override {
    std::lock_guard lock(mutex_);

    if (auto it = allTasks_.find(taskId); it != allTasks_.end()) {
      it->second->cancel();

      for (const auto &depId : dagResolver_.getDependents(taskId)) {
        if (auto depTask = dagResolver_.getTask(depId)) {
          depTask->setStatus(TaskStatus::Failed);
        }
      }

      Metrics::instance().taskCancelled();
      return true;
    }

    return false;
  }

  void cancelAll() override {
    std::lock_guard lock(mutex_);

    for (auto &[id, task] : allTasks_) {
      if (task->getStatus() == TaskStatus::Pending ||
          task->getStatus() == TaskStatus::Ready) {
        task->cancel();
        Metrics::instance().taskCancelled();
      }
    }
  }

  [[nodiscard]] size_t pendingCount() const noexcept override {
    return pendingCount_.load(std::memory_order_acquire);
  }

protected:
  virtual void addTaskToQueue(TaskPtr task) = 0;
  [[nodiscard]] virtual TaskPtr selectNextTask() = 0;
  virtual void removeTaskFromQueue(TaskId taskId) = 0;

  void onTaskCompleted(TaskId taskId) {
    std::lock_guard lock(mutex_);

    dagResolver_.notifyTaskCompleted(taskId);
    dagResolver_.unregisterTask(taskId);
    allTasks_.erase(taskId);

    pendingCount_.fetch_sub(1, std::memory_order_relaxed);

    taskReady_.notify_one();
    completionCv_.notify_all();
  }

  [[nodiscard]] bool isTaskReady(const TaskPtr &task) const {
    return task && task->getStatus() == TaskStatus::Pending &&
           task->areDependenciesSatisfied() && !task->isCancellationRequested();
  }

  ThreadPool threadPool_;
  std::shared_ptr<IResourceManager> resourceManager_;
  DAGResolver dagResolver_;

  mutable std::mutex mutex_;
  std::condition_variable taskReady_;
  std::condition_variable completionCv_;

  std::atomic<bool> running_;
  std::atomic<size_t> pendingCount_;

  std::unordered_map<TaskId, TaskPtr> allTasks_;

private:
  void schedulerLoop(std::stop_token stopToken) {
    LOG_DEBUG("Scheduler loop started");

    while (!stopToken.stop_requested()) {
      TaskPtr task;

      {
        std::unique_lock lock(mutex_);

        // Wait for tasks to be available
        taskReady_.wait_for(lock, std::chrono::milliseconds(10), [&] {
          return stopToken.stop_requested() ||
                 pendingCount_.load(std::memory_order_relaxed) > 0;
        });

        if (stopToken.stop_requested()) {
          break;
        }

        task = selectNextTask();
        if (task && isTaskReady(task)) {
          task->setStatus(TaskStatus::Ready);
          removeTaskFromQueue(task->getId());
        } else {
          task = nullptr;
        }
      }

      if (task) {
        auto taskId = task->getId();
        auto taskName = task->getName();
        auto taskPriority = task->getPriority();
        auto taskDuration = task->getEstimatedDuration();

        auto wrappedTask = Task::create(
            taskId, taskName,
            [this, originalTask = std::move(task), taskId]() mutable {
              originalTask->execute();
              onTaskCompleted(taskId);
            },
            taskPriority, taskDuration);

        // Retry submission until successful to ensure no tasks are dropped
        while (running_.load(std::memory_order_relaxed) &&
               !threadPool_.submit(wrappedTask)) {
          std::this_thread::yield();
        }
      }
    }

    LOG_DEBUG("Scheduler loop stopped");
  }

  std::jthread schedulerThread_;
};

} // namespace scheduler
