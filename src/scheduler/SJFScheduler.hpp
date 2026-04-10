#pragma once

/**
 * @file SJFScheduler.hpp
 * @brief Shortest Job First scheduler implementation.
 *
 * Executes tasks in order of estimated execution time (shortest first).
 * Optimal for minimizing average waiting time.
 */

#include "SchedulerBase.hpp"
#include <functional>
#include <queue>


namespace scheduler {

/**
 * @class SJFScheduler
 * @brief Scheduler that executes shortest tasks first.
 *
 * Uses estimated execution duration to order tasks.
 * Optimal for minimizing average waiting time when estimates are accurate.
 */
class SJFScheduler : public SchedulerBase {
public:
  /**
   * @brief Constructs an SJF scheduler.
   * @param numThreads Number of worker threads
   * @param resourceManager Optional resource manager
   */
  explicit SJFScheduler(
      size_t numThreads = std::thread::hardware_concurrency(),
      std::shared_ptr<IResourceManager> resourceManager = nullptr)
      : SchedulerBase(numThreads, std::move(resourceManager)) {}

  /**
   * @brief Factory method for creating an SJF scheduler.
   */
  [[nodiscard]] static std::shared_ptr<SJFScheduler>
  create(size_t numThreads = std::thread::hardware_concurrency(),
         std::shared_ptr<IResourceManager> resourceManager = nullptr) {
    return std::make_shared<SJFScheduler>(numThreads,
                                          std::move(resourceManager));
  }

  [[nodiscard]] std::string getName() const override { return "SJFScheduler"; }

protected:
  void addTaskToQueue(TaskPtr task) override {
    taskQueue_.push(std::move(task));
  }

  [[nodiscard]] TaskPtr selectNextTask() override {
    std::vector<TaskPtr> notReady;
    TaskPtr result = nullptr;

    while (!taskQueue_.empty()) {
      auto task = taskQueue_.top();
      taskQueue_.pop();

      if (isTaskReady(task)) {
        result = task;
        for (auto &t : notReady) {
          taskQueue_.push(std::move(t));
        }
        return result;
      }

      if (task->getStatus() == TaskStatus::Pending) {
        notReady.push_back(std::move(task));
      }
    }

    for (auto &t : notReady) {
      taskQueue_.push(std::move(t));
    }

    return nullptr;
  }

  void removeTaskFromQueue(TaskId taskId) override { (void)taskId; }

private:
  /// Comparator for duration-based ordering
  struct DurationComparator {
    bool operator()(const TaskPtr &a, const TaskPtr &b) const {
      // Shorter duration comes first (min-heap)
      if (a->getEstimatedDuration() != b->getEstimatedDuration()) {
        return a->getEstimatedDuration() > b->getEstimatedDuration();
      }
      // For equal duration, earlier submit time comes first
      return a->getSubmitTime() > b->getSubmitTime();
    }
  };

  std::priority_queue<TaskPtr, std::vector<TaskPtr>, DurationComparator>
      taskQueue_;
};

} // namespace scheduler
