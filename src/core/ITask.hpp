#pragma once

/**
 * @file ITask.hpp
 * @brief Abstract interface for all schedulable tasks.
 *
 * This interface defines the contract that all tasks must fulfill,
 * enabling polymorphic task handling while maintaining type safety.
 */

#include "Types.hpp"
#include <memory>
#include <string>
#include <vector>


namespace scheduler {

/**
 * @class ITask
 * @brief Abstract base class defining the task interface.
 *
 * All concrete task implementations must inherit from this interface.
 * The interface supports:
 * - Unique identification
 * - Priority-based scheduling
 * - Execution time estimation for SJF
 * - DAG-based dependencies
 * - Resource requirements
 */
class ITask {
public:
  virtual ~ITask() = default;

  // Prevent copying but allow moving
  ITask(const ITask &) = delete;
  ITask &operator=(const ITask &) = delete;
  ITask(ITask &&) = default;
  ITask &operator=(ITask &&) = default;

  // ========================================================================
  // Identity
  // ========================================================================

  /// Returns the unique identifier for this task
  [[nodiscard]] virtual TaskId getId() const noexcept = 0;

  /// Returns a human-readable name for debugging/logging
  [[nodiscard]] virtual std::string getName() const = 0;

  // ========================================================================
  // Scheduling Properties
  // ========================================================================

  /// Returns the priority level (higher = more important)
  [[nodiscard]] virtual Priority getPriority() const noexcept = 0;

  /// Returns estimated execution duration for SJF scheduling
  [[nodiscard]] virtual Duration getEstimatedDuration() const noexcept = 0;

  /// Returns the time when task was submitted
  [[nodiscard]] virtual TimePoint getSubmitTime() const noexcept = 0;

  // ========================================================================
  // Dependencies
  // ========================================================================

  /// Returns list of task IDs that must complete before this task
  [[nodiscard]] virtual std::vector<TaskId> getDependencies() const = 0;

  /// Returns true if all dependencies have been satisfied
  [[nodiscard]] virtual bool areDependenciesSatisfied() const noexcept = 0;

  /// Marks a dependency as completed
  virtual void markDependencyCompleted(TaskId dependencyId) = 0;

  // ========================================================================
  // Resource Requirements
  // ========================================================================

  /// Returns the resource requirements for this task
  [[nodiscard]] virtual ResourceRequirements
  getResourceRequirements() const noexcept = 0;

  // ========================================================================
  // Status
  // ========================================================================

  /// Returns the current status of the task
  [[nodiscard]] virtual TaskStatus getStatus() const noexcept = 0;

  /// Sets the task status
  virtual void setStatus(TaskStatus status) noexcept = 0;

  // ========================================================================
  // Execution
  // ========================================================================

  /// Executes the task and returns the result
  [[nodiscard]] virtual TaskResult execute() = 0;

  /// Requests cancellation of the task
  virtual void cancel() noexcept = 0;

  /// Returns true if cancellation has been requested
  [[nodiscard]] virtual bool isCancellationRequested() const noexcept = 0;

protected:
  ITask() = default;
};

/// Shared pointer type for tasks
using TaskPtr = std::shared_ptr<ITask>;

/// Weak pointer type for tasks (used in dependency tracking)
using TaskWeakPtr = std::weak_ptr<ITask>;

} // namespace scheduler
