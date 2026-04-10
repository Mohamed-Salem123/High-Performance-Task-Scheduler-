#pragma once

/**
 * @file DAGResolver.hpp
 * @brief DAG-based dependency resolution for task scheduling.
 */

#include "ITask.hpp"
#include "Logger.hpp"
#include <queue>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <vector>


namespace scheduler {

/**
 * @class DAGResolver
 * @brief Resolves task dependencies using topological sorting.
 */
class DAGResolver {
public:
  struct CycleCheckResult {
    bool hasCycle = false;
    std::vector<TaskId> cycleParticipants;
  };

  void registerTask(TaskPtr task) {
    std::lock_guard lock(mutex_);

    const auto id = task->getId();
    if (tasks_.contains(id)) {
      std::ostringstream oss;
      oss << "Task with ID " << id << " already registered";
      throw std::invalid_argument(oss.str());
    }

    tasks_[id] = task;

    for (const auto &depId : task->getDependencies()) {
      dependents_[depId].insert(id);
    }

    LOG_DEBUG("Registered task {} with {} dependencies",
              task->getName().c_str(), task->getDependencies().size());
  }

  void unregisterTask(TaskId taskId) {
    std::lock_guard lock(mutex_);

    if (auto it = tasks_.find(taskId); it != tasks_.end()) {
      for (const auto &depId : it->second->getDependencies()) {
        if (dependents_.contains(depId)) {
          dependents_[depId].erase(taskId);
        }
      }
      tasks_.erase(it);
    }
    dependents_.erase(taskId);
  }

  [[nodiscard]] CycleCheckResult checkForCycles() const {
    std::lock_guard lock(mutex_);

    std::unordered_map<TaskId, size_t> inDegree;

    for (const auto &[id, task] : tasks_) {
      if (!inDegree.contains(id)) {
        inDegree[id] = 0;
      }
      for (const auto &depId : task->getDependencies()) {
        if (tasks_.contains(depId)) {
          inDegree[id]++;
        }
      }
    }

    std::queue<TaskId> ready;
    for (const auto &[id, degree] : inDegree) {
      if (degree == 0) {
        ready.push(id);
      }
    }

    size_t processedCount = 0;
    while (!ready.empty()) {
      const auto current = ready.front();
      ready.pop();
      processedCount++;

      if (dependents_.contains(current)) {
        for (const auto &depId : dependents_.at(current)) {
          if (--inDegree[depId] == 0) {
            ready.push(depId);
          }
        }
      }
    }

    if (processedCount < tasks_.size()) {
      CycleCheckResult result;
      result.hasCycle = true;
      for (const auto &[id, degree] : inDegree) {
        if (degree > 0) {
          result.cycleParticipants.push_back(id);
        }
      }
      return result;
    }

    return {false, {}};
  }

  [[nodiscard]] std::vector<TaskPtr> getReadyTasks() const {
    std::lock_guard lock(mutex_);

    std::vector<TaskPtr> ready;
    for (const auto &[id, task] : tasks_) {
      if (task->getStatus() == TaskStatus::Pending &&
          task->areDependenciesSatisfied()) {
        ready.push_back(task);
      }
    }
    return ready;
  }

  void notifyTaskCompleted(TaskId completedTaskId) {
    std::lock_guard lock(mutex_);

    if (!dependents_.contains(completedTaskId)) {
      return;
    }

    for (const auto &dependentId : dependents_[completedTaskId]) {
      if (auto it = tasks_.find(dependentId); it != tasks_.end()) {
        it->second->markDependencyCompleted(completedTaskId);
        LOG_TRACE("Marked dependency {} completed for task {}", completedTaskId,
                  dependentId);
      }
    }
  }

  [[nodiscard]] TaskPtr getTask(TaskId taskId) const {
    std::lock_guard lock(mutex_);
    if (auto it = tasks_.find(taskId); it != tasks_.end()) {
      return it->second;
    }
    return nullptr;
  }

  [[nodiscard]] std::unordered_set<TaskId> getDependents(TaskId taskId) const {
    std::lock_guard lock(mutex_);
    if (auto it = dependents_.find(taskId); it != dependents_.end()) {
      return it->second;
    }
    return {};
  }

  [[nodiscard]] std::vector<TaskId> getTopologicalOrder() const {
    std::lock_guard lock(mutex_);

    std::unordered_map<TaskId, size_t> inDegree;
    for (const auto &[id, task] : tasks_) {
      if (!inDegree.contains(id)) {
        inDegree[id] = 0;
      }
      for (const auto &depId : task->getDependencies()) {
        if (tasks_.contains(depId)) {
          inDegree[id]++;
        }
      }
    }

    std::queue<TaskId> ready;
    for (const auto &[id, degree] : inDegree) {
      if (degree == 0) {
        ready.push(id);
      }
    }

    std::vector<TaskId> order;
    order.reserve(tasks_.size());

    while (!ready.empty()) {
      const auto current = ready.front();
      ready.pop();
      order.push_back(current);

      if (dependents_.contains(current)) {
        for (const auto &depId : dependents_.at(current)) {
          if (--inDegree[depId] == 0) {
            ready.push(depId);
          }
        }
      }
    }

    if (order.size() < tasks_.size()) {
      throw std::runtime_error("Cycle detected in task dependencies");
    }

    return order;
  }

  [[nodiscard]] size_t size() const noexcept {
    std::lock_guard lock(mutex_);
    return tasks_.size();
  }

  void clear() {
    std::lock_guard lock(mutex_);
    tasks_.clear();
    dependents_.clear();
  }

private:
  mutable std::mutex mutex_;
  std::unordered_map<TaskId, TaskPtr> tasks_;
  std::unordered_map<TaskId, std::unordered_set<TaskId>> dependents_;
};

} // namespace scheduler
