#pragma once

/**
 * @file Types.hpp
 * @brief Common type definitions and aliases for the task scheduler.
 * 
 * This header provides a centralized location for all shared types,
 * ensuring consistency across the codebase and enabling easy modifications.
 */

#include <cstdint>
#include <chrono>
#include <string>
#include <functional>
#include <memory>
#include <variant>
#include <expected>
#include <optional>

namespace scheduler {

// ============================================================================
// Fundamental Type Aliases
// ============================================================================

/// Unique identifier for tasks
using TaskId = std::uint64_t;

/// Priority level (higher values = higher priority)
using Priority = std::int32_t;

/// Duration type for time measurements
using Duration = std::chrono::microseconds;

/// Steady clock for timing operations
using Clock = std::chrono::steady_clock;

/// Time point for scheduling
using TimePoint = Clock::time_point;

/// Resource units (abstract measure for CPU/memory)
using ResourceUnits = std::uint32_t;

// ============================================================================
// Priority Constants
// ============================================================================

namespace priority {
    constexpr Priority LOWEST    = 0;
    constexpr Priority LOW       = 25;
    constexpr Priority NORMAL    = 50;
    constexpr Priority HIGH      = 75;
    constexpr Priority HIGHEST   = 100;
    constexpr Priority CRITICAL  = 127;
}

// ============================================================================
// Task Status and Results
// ============================================================================

/// Represents the current state of a task
enum class TaskStatus : std::uint8_t {
    Pending,      ///< Task is waiting to be scheduled
    Ready,        ///< Task dependencies are satisfied, ready to run
    Running,      ///< Task is currently executing
    Completed,    ///< Task finished successfully
    Failed,       ///< Task encountered an error
    Cancelled     ///< Task was cancelled before completion
};

/// Error types that can occur during task execution
enum class TaskError : std::uint8_t {
    None,
    ExecutionFailed,
    Timeout,
    ResourceUnavailable,
    DependencyFailed,
    Cancelled
};

/// Result of a task execution
struct TaskResult {
    TaskStatus status = TaskStatus::Pending;
    TaskError error = TaskError::None;
    Duration executionTime{0};
    std::string errorMessage;
    
    [[nodiscard]] bool isSuccess() const noexcept {
        return status == TaskStatus::Completed && error == TaskError::None;
    }
    
    [[nodiscard]] static TaskResult success(Duration execTime) noexcept {
        return {TaskStatus::Completed, TaskError::None, execTime, {}};
    }
    
    [[nodiscard]] static TaskResult failure(TaskError err, std::string msg = {}) noexcept {
        return {TaskStatus::Failed, err, Duration{0}, std::move(msg)};
    }
};

// ============================================================================
// Resource Requirements
// ============================================================================

/// Resource requirements for a task
struct ResourceRequirements {
    ResourceUnits cpuUnits = 1;     ///< Number of CPU units required
    ResourceUnits memoryMB = 64;    ///< Memory required in MB
    
    [[nodiscard]] bool operator==(const ResourceRequirements&) const = default;
};

// ============================================================================
// Scheduler Statistics
// ============================================================================

/// Statistics for scheduler performance monitoring
struct SchedulerStats {
    std::uint64_t tasksSubmitted = 0;
    std::uint64_t tasksCompleted = 0;
    std::uint64_t tasksFailed = 0;
    std::uint64_t tasksCancelled = 0;
    Duration totalExecutionTime{0};
    Duration averageLatency{0};
    Duration averageWaitTime{0};
    double throughputPerSecond = 0.0;
    
    [[nodiscard]] std::uint64_t tasksInFlight() const noexcept {
        return tasksSubmitted - tasksCompleted - tasksFailed - tasksCancelled;
    }
};

// ============================================================================
// Callable Types
// ============================================================================

/// Generic task callable type
using TaskCallable = std::function<void()>;

/// Task callable with result
using TaskCallableWithResult = std::function<TaskResult()>;

} // namespace scheduler
