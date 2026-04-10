#pragma once

/**
 * @file Task.hpp
 * @brief Concrete implementation of ITask wrapping callable objects.
 */

#include "ITask.hpp"
#include <atomic>
#include <mutex>
#include <sstream>
#include <unordered_set>


namespace scheduler {

/**
 * @class Task
 * @brief Concrete task implementation wrapping a callable.
 */
class Task : public ITask {
public:
  Task(TaskId id, std::string name, TaskCallable callable,
       Priority priority = priority::NORMAL,
       Duration estimatedDuration = Duration{1000},
       std::vector<TaskId> dependencies = {},
       ResourceRequirements resources = {})
      : id_(id), name_(std::move(name)), callable_(std::move(callable)),
        priority_(priority), estimatedDuration_(estimatedDuration),
        dependencies_(std::move(dependencies)), resources_(resources),
        submitTime_(Clock::now()), status_(TaskStatus::Pending),
        cancellationRequested_(false) {
    for (const auto &depId : dependencies_) {
      pendingDependencies_.insert(depId);
    }
  }

  [[nodiscard]] static std::shared_ptr<Task>
  create(TaskId id, std::string name, TaskCallable callable,
         Priority priority = priority::NORMAL,
         Duration estimatedDuration = Duration{1000},
         std::vector<TaskId> dependencies = {},
         ResourceRequirements resources = {}) {
    return std::make_shared<Task>(id, std::move(name), std::move(callable),
                                  priority, estimatedDuration,
                                  std::move(dependencies), resources);
  }

  [[nodiscard]] TaskId getId() const noexcept override { return id_; }
  [[nodiscard]] std::string getName() const override { return name_; }
  [[nodiscard]] Priority getPriority() const noexcept override {
    return priority_;
  }
  [[nodiscard]] Duration getEstimatedDuration() const noexcept override {
    return estimatedDuration_;
  }
  [[nodiscard]] TimePoint getSubmitTime() const noexcept override {
    return submitTime_;
  }
  [[nodiscard]] std::vector<TaskId> getDependencies() const override {
    return dependencies_;
  }

  [[nodiscard]] bool areDependenciesSatisfied() const noexcept override {
    std::lock_guard lock(dependencyMutex_);
    return pendingDependencies_.empty();
  }

  void markDependencyCompleted(TaskId dependencyId) override {
    std::lock_guard lock(dependencyMutex_);
    pendingDependencies_.erase(dependencyId);
  }

  [[nodiscard]] ResourceRequirements
  getResourceRequirements() const noexcept override {
    return resources_;
  }

  [[nodiscard]] TaskStatus getStatus() const noexcept override {
    return status_.load(std::memory_order_acquire);
  }

  void setStatus(TaskStatus status) noexcept override {
    status_.store(status, std::memory_order_release);
  }

  [[nodiscard]] TaskResult execute() override {
    if (isCancellationRequested()) {
      setStatus(TaskStatus::Cancelled);
      return TaskResult::failure(TaskError::Cancelled, "Task was cancelled");
    }

    if (!areDependenciesSatisfied()) {
      return TaskResult::failure(TaskError::DependencyFailed,
                                 "Dependencies not satisfied");
    }

    setStatus(TaskStatus::Running);
    const auto startTime = Clock::now();

    try {
      callable_();

      if (isCancellationRequested()) {
        setStatus(TaskStatus::Cancelled);
        return TaskResult::failure(TaskError::Cancelled,
                                   "Task cancelled during execution");
      }

      const auto endTime = Clock::now();
      const auto execTime =
          std::chrono::duration_cast<Duration>(endTime - startTime);

      setStatus(TaskStatus::Completed);
      return TaskResult::success(execTime);

    } catch (const std::exception &e) {
      setStatus(TaskStatus::Failed);
      std::ostringstream oss;
      oss << "Exception: " << e.what();
      return TaskResult::failure(TaskError::ExecutionFailed, oss.str());
    } catch (...) {
      setStatus(TaskStatus::Failed);
      return TaskResult::failure(TaskError::ExecutionFailed,
                                 "Unknown exception occurred");
    }
  }

  void cancel() noexcept override {
    cancellationRequested_.store(true, std::memory_order_release);
  }

  [[nodiscard]] bool isCancellationRequested() const noexcept override {
    return cancellationRequested_.load(std::memory_order_acquire);
  }

  [[nodiscard]] size_t getPendingDependencyCount() const noexcept {
    std::lock_guard lock(dependencyMutex_);
    return pendingDependencies_.size();
  }

private:
  const TaskId id_;
  const std::string name_;
  const TaskCallable callable_;
  const Priority priority_;
  const Duration estimatedDuration_;
  const std::vector<TaskId> dependencies_;
  const ResourceRequirements resources_;
  const TimePoint submitTime_;

  std::atomic<TaskStatus> status_;
  std::atomic<bool> cancellationRequested_;

  mutable std::mutex dependencyMutex_;
  std::unordered_set<TaskId> pendingDependencies_;
};

} // namespace scheduler
