#pragma once

/**
 * @file PriorityScheduler.hpp
 * @brief Priority-based task scheduler implementation.
 *
 * Executes tasks in order of priority (highest priority first).
 * Uses a max-heap for O(log n) insertion and O(1) access to highest priority.
 */

#include "SchedulerBase.hpp"
#include <functional>
#include <queue>


namespace scheduler {

/**
 * @class PriorityScheduler
 * @brief Scheduler that executes tasks by priority.
 *
 * Tasks with higher priority values are executed first.
 * Within the same priority level, tasks are executed in FIFO order.
 */
class PriorityScheduler : public SchedulerBase {
public:
  /**
   * @brief Constructs a priority scheduler.
   * @param numThreads Number of worker threads
   * @param resourceManager Optional resource manager
   */
  explicit PriorityScheduler(
      size_t numThreads = std::thread::hardware_concurrency(),
      std::shared_ptr<IResourceManager> resourceManager = nullptr)
      : SchedulerBase(numThreads, std::move(resourceManager)) {}

  /**
   * @brief Factory method for creating a priority scheduler.
   */
  [[nodiscard]] static std::shared_ptr<PriorityScheduler>
  create(size_t numThreads = std::thread::hardware_concurrency(),
         std::shared_ptr<IResourceManager> resourceManager = nullptr) {
    return std::make_shared<PriorityScheduler>(numThreads,
                                               std::move(resourceManager));
  }

  [[nodiscard]] std::string getName() const override {
    return "PriorityScheduler";
  }

protected:
  void addTaskToQueue(TaskPtr task) override {
    taskQueue_.push(std::move(task));
  }

  [[nodiscard]] TaskPtr selectNextTask() override {
    // Find the highest priority task that is ready
    std::vector<TaskPtr> notReady;
    TaskPtr result = nullptr;

    while (!taskQueue_.empty()) {
      auto task = taskQueue_.top();
      taskQueue_.pop();

      if (isTaskReady(task)) {
        result = task;
        // Put back tasks we extracted
        for (auto &t : notReady) {
          taskQueue_.push(std::move(t));
        }
        return result;
      }

      // Task not ready - keep for later
      if (task->getStatus() == TaskStatus::Pending) {
        notReady.push_back(std::move(task));
      }
    }

    // Put back all not-ready tasks
    for (auto &t : notReady) {
      taskQueue_.push(std::move(t));
    }

    return nullptr;
  }

  void removeTaskFromQueue(TaskId taskId) override {
    // Priority queue doesn't support removal, handled in selectNextTask
    (void)taskId;
  }

private:
  /// Comparator for priority-based ordering
  struct PriorityComparator {
    bool operator()(const TaskPtr &a, const TaskPtr &b) const {
      // Higher priority comes first (max-heap)
      if (a->getPriority() != b->getPriority()) {
        return a->getPriority() < b->getPriority();
      }
      // For equal priority, earlier submit time comes first
      return a->getSubmitTime() > b->getSubmitTime();
    }
  };

  std::priority_queue<TaskPtr, std::vector<TaskPtr>, PriorityComparator>
      taskQueue_;
};

} // namespace scheduler
