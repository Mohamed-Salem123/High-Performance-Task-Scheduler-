#pragma once

/**
 * @file Metrics.hpp
 * @brief Lock-free metrics collection for scheduler performance monitoring.
 */

#include "Types.hpp"
#include <atomic>
#include <chrono>
#include <iomanip>
#include <mutex>
#include <sstream>


namespace scheduler {

/**
 * @class Metrics
 * @brief Collects and reports scheduler performance metrics.
 */
class Metrics {
public:
  [[nodiscard]] static Metrics &instance() {
    static Metrics metrics;
    return metrics;
  }

  void taskSubmitted() noexcept {
    tasksSubmitted_.fetch_add(1, std::memory_order_relaxed);
  }

  void taskCompleted() noexcept {
    tasksCompleted_.fetch_add(1, std::memory_order_relaxed);
  }

  void taskFailed() noexcept {
    tasksFailed_.fetch_add(1, std::memory_order_relaxed);
  }

  void taskCancelled() noexcept {
    tasksCancelled_.fetch_add(1, std::memory_order_relaxed);
  }

  void recordExecutionTime(Duration duration) noexcept {
    std::lock_guard lock(timingMutex_);
    totalExecutionTime_ += duration;
    executionTimeSum_ += duration.count();
    ++executionTimeCount_;

    if (duration.count() < minExecutionTime_) {
      minExecutionTime_ = duration.count();
    }
    if (duration.count() > maxExecutionTime_) {
      maxExecutionTime_ = duration.count();
    }
  }

  void recordWaitTime(Duration duration) noexcept {
    std::lock_guard lock(timingMutex_);
    totalWaitTime_ += duration;
    waitTimeSum_ += duration.count();
    ++waitTimeCount_;
  }

  void recordLatency(Duration duration) noexcept {
    std::lock_guard lock(timingMutex_);
    totalLatency_ += duration;
    latencySum_ += duration.count();
    ++latencyCount_;
  }

  [[nodiscard]] SchedulerStats getStats() const {
    SchedulerStats stats;

    stats.tasksSubmitted = tasksSubmitted_.load(std::memory_order_relaxed);
    stats.tasksCompleted = tasksCompleted_.load(std::memory_order_relaxed);
    stats.tasksFailed = tasksFailed_.load(std::memory_order_relaxed);
    stats.tasksCancelled = tasksCancelled_.load(std::memory_order_relaxed);

    {
      std::lock_guard lock(timingMutex_);
      stats.totalExecutionTime = totalExecutionTime_;

      if (executionTimeCount_ > 0) {
        stats.averageLatency =
            Duration{static_cast<int64_t>(latencySum_ / latencyCount_)};
      }

      if (waitTimeCount_ > 0) {
        stats.averageWaitTime =
            Duration{static_cast<int64_t>(waitTimeSum_ / waitTimeCount_)};
      }
    }

    const auto now = Clock::now();
    const auto elapsed =
        std::chrono::duration_cast<std::chrono::seconds>(now - startTime_)
            .count();
    if (elapsed > 0) {
      stats.throughputPerSecond =
          static_cast<double>(stats.tasksCompleted) / elapsed;
    }

    return stats;
  }

  [[nodiscard]] std::string formatStats() const {
    const auto stats = getStats();
    std::ostringstream oss;

    oss << "=== Scheduler Metrics ===\n";
    oss << "Tasks Submitted:  " << stats.tasksSubmitted << "\n";
    oss << "Tasks Completed:  " << stats.tasksCompleted << "\n";
    oss << "Tasks Failed:     " << stats.tasksFailed << "\n";
    oss << "Tasks Cancelled:  " << stats.tasksCancelled << "\n";
    oss << "Tasks In-Flight:  " << stats.tasksInFlight() << "\n";
    oss << "Avg Latency:      " << stats.averageLatency.count() << " us\n";
    oss << "Avg Wait Time:    " << stats.averageWaitTime.count() << " us\n";
    oss << std::fixed << std::setprecision(2);
    oss << "Throughput:       " << stats.throughputPerSecond << " tasks/sec\n";

    {
      std::lock_guard lock(timingMutex_);
      if (executionTimeCount_ > 0) {
        oss << "Min Exec Time:    " << minExecutionTime_ << " us\n";
        oss << "Max Exec Time:    " << maxExecutionTime_ << " us\n";
        oss << "Avg Exec Time:    " << (executionTimeSum_ / executionTimeCount_)
            << " us\n";
      }
    }

    return oss.str();
  }

  void reset() noexcept {
    tasksSubmitted_.store(0, std::memory_order_relaxed);
    tasksCompleted_.store(0, std::memory_order_relaxed);
    tasksFailed_.store(0, std::memory_order_relaxed);
    tasksCancelled_.store(0, std::memory_order_relaxed);

    std::lock_guard lock(timingMutex_);
    totalExecutionTime_ = Duration{0};
    totalWaitTime_ = Duration{0};
    totalLatency_ = Duration{0};
    executionTimeSum_ = 0;
    waitTimeSum_ = 0;
    latencySum_ = 0;
    executionTimeCount_ = 0;
    waitTimeCount_ = 0;
    latencyCount_ = 0;
    minExecutionTime_ = std::numeric_limits<int64_t>::max();
    maxExecutionTime_ = 0;

    startTime_ = Clock::now();
  }

private:
  Metrics() : startTime_(Clock::now()) { reset(); }

  std::atomic<std::uint64_t> tasksSubmitted_{0};
  std::atomic<std::uint64_t> tasksCompleted_{0};
  std::atomic<std::uint64_t> tasksFailed_{0};
  std::atomic<std::uint64_t> tasksCancelled_{0};

  mutable std::mutex timingMutex_;
  Duration totalExecutionTime_{0};
  Duration totalWaitTime_{0};
  Duration totalLatency_{0};
  int64_t executionTimeSum_ = 0;
  int64_t waitTimeSum_ = 0;
  int64_t latencySum_ = 0;
  std::uint64_t executionTimeCount_ = 0;
  std::uint64_t waitTimeCount_ = 0;
  std::uint64_t latencyCount_ = 0;
  int64_t minExecutionTime_ = 0;
  int64_t maxExecutionTime_ = 0;

  TimePoint startTime_;
};

/**
 * @class ScopedTimer
 * @brief RAII helper for timing code blocks.
 */
class ScopedTimer {
public:
  explicit ScopedTimer(Duration &output)
      : output_(output), start_(Clock::now()) {}

  ~ScopedTimer() {
    output_ = std::chrono::duration_cast<Duration>(Clock::now() - start_);
  }

  ScopedTimer(const ScopedTimer &) = delete;
  ScopedTimer &operator=(const ScopedTimer &) = delete;

private:
  Duration &output_;
  TimePoint start_;
};

} // namespace scheduler
