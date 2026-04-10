#pragma once

/**
 * @file RoundRobinScheduler.hpp
 * @brief Round Robin scheduler implementation.
 *
 * Executes tasks in FIFO order, giving each task a fair chance.
 * Provides good response time for interactive workloads.
 */

#include "SchedulerBase.hpp"
#include <deque>

namespace scheduler {

/**
 * @class RoundRobinScheduler
 * @brief FIFO scheduler with optional time quantum.
 *
 * Tasks are executed in submission order.
 * Fair scheduling that prevents starvation.
 */
class RoundRobinScheduler : public SchedulerBase {
public:
  /**
   * @brief Constructs a round robin scheduler.
   * @param numThreads Number of worker threads
   * @param resourceManager Optional resource manager
   */
  explicit RoundRobinScheduler(
      size_t numThreads = std::thread::hardware_concurrency(),
      std::shared_ptr<IResourceManager> resourceManager = nullptr)
      : SchedulerBase(numThreads, std::move(resourceManager)) {}

  /**
   * @brief Factory method for creating a round robin scheduler.
   */
  [[nodiscard]] static std::shared_ptr<RoundRobinScheduler>
  create(size_t numThreads = std::thread::hardware_concurrency(),
         std::shared_ptr<IResourceManager> resourceManager = nullptr) {
    return std::make_shared<RoundRobinScheduler>(numThreads,
                                                 std::move(resourceManager));
  }

  [[nodiscard]] std::string getName() const override {
    return "RoundRobinScheduler";
  }

protected:
  void addTaskToQueue(TaskPtr task) override {
    taskQueue_.push_back(std::move(task));
  }

  [[nodiscard]] TaskPtr selectNextTask() override {
    if (taskQueue_.empty()) {
      return nullptr;
    }

    // Find first ready task
    size_t checked = 0;
    const size_t size = taskQueue_.size();

    while (checked < size) {
      auto task = taskQueue_.front();
      taskQueue_.pop_front();

      if (isTaskReady(task)) {
        return task;
      }

      // Not ready - move to back for later
      if (task->getStatus() == TaskStatus::Pending) {
        taskQueue_.push_back(std::move(task));
      }

      ++checked;
    }

    return nullptr;
  }

  void removeTaskFromQueue(TaskId taskId) override {
    std::erase_if(taskQueue_,
                  [taskId](const TaskPtr &t) { return t->getId() == taskId; });
  }

private:
  std::deque<TaskPtr> taskQueue_;
};

} // namespace scheduler
