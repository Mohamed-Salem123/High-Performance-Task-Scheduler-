#pragma once

/**
 * @file IScheduler.hpp
 * @brief Abstract interface for task schedulers.
 *
 * Defines the contract that all scheduling algorithms must fulfill,
 * enabling runtime selection of scheduling strategies.
 */

#include "../core/ITask.hpp"
#include "../core/Types.hpp"
#include <string>


namespace scheduler {

/**
 * @class IScheduler
 * @brief Abstract interface for task scheduling algorithms.
 *
 * All concrete schedulers must implement this interface.
 * Enables the Strategy pattern for interchangeable scheduling algorithms.
 */
class IScheduler {
public:
  virtual ~IScheduler() = default;

  // ========================================================================
  // Lifecycle
  // ========================================================================

  /**
   * @brief Starts the scheduler.
   */
  virtual void start() = 0;

  /**
   * @brief Stops the scheduler gracefully.
   * @param waitForCompletion If true, wait for in-flight tasks to complete
   */
  virtual void stop(bool waitForCompletion = true) = 0;

  /**
   * @brief Returns true if the scheduler is running.
   */
  [[nodiscard]] virtual bool isRunning() const noexcept = 0;

  // ========================================================================
  // Task Submission
  // ========================================================================

  /**
   * @brief Submits a task for scheduling.
   * @param task The task to schedule
   * @return true if submitted successfully
   */
  virtual bool submit(TaskPtr task) = 0;

  /**
   * @brief Submits multiple tasks for scheduling.
   * @param tasks Vector of tasks to schedule
   * @return Number of tasks successfully submitted
   */
  virtual size_t submitBatch(std::vector<TaskPtr> tasks) {
    size_t count = 0;
    for (auto &task : tasks) {
      if (submit(std::move(task))) {
        ++count;
      }
    }
    return count;
  }

  // ========================================================================
  // Statistics
  // ========================================================================

  /**
   * @brief Returns scheduler statistics.
   */
  [[nodiscard]] virtual SchedulerStats getStats() const = 0;

  /**
   * @brief Returns the scheduler name.
   */
  [[nodiscard]] virtual std::string getName() const = 0;

  // ========================================================================
  // Wait Operations
  // ========================================================================

  /**
   * @brief Waits until all submitted tasks complete.
   * @param timeout Maximum time to wait (default: infinite)
   * @return true if all tasks completed, false if timed out
   */
  virtual bool waitForAll(
      std::chrono::milliseconds timeout = std::chrono::milliseconds::max()) = 0;

  // ========================================================================
  // Task Management
  // ========================================================================

  /**
   * @brief Cancels a specific task.
   * @param taskId ID of the task to cancel
   * @return true if task was found and cancelled
   */
  virtual bool cancelTask(TaskId taskId) = 0;

  /**
   * @brief Cancels all pending tasks.
   */
  virtual void cancelAll() = 0;

  /**
   * @brief Returns the number of pending tasks.
   */
  [[nodiscard]] virtual size_t pendingCount() const noexcept = 0;

protected:
  IScheduler() = default;
};

/// Shared pointer type for schedulers
using SchedulerPtr = std::shared_ptr<IScheduler>;

} // namespace scheduler
