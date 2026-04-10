/**
 * @file test_main.cpp
 * @brief Unit tests for the task scheduler.
 */

#include <cassert>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>


#include "core/DAGResolver.hpp"
#include "core/Logger.hpp"
#include "core/Metrics.hpp"
#include "core/Task.hpp"
#include "core/Types.hpp"
#include "resources/ResourceManager.hpp"
#include "scheduler/PriorityScheduler.hpp"
#include "scheduler/RoundRobinScheduler.hpp"
#include "scheduler/SJFScheduler.hpp"
#include "threadpool/LockFreeQueue.hpp"
#include "threadpool/ThreadPool.hpp"


using namespace scheduler;

struct TestResult {
  std::string name;
  bool passed;
  std::string message;
};

std::vector<TestResult> testResults;

#define TEST(name)                                                             \
  void test_##name();                                                          \
  bool register_##name = []() {                                                \
    try {                                                                      \
      test_##name();                                                           \
      testResults.push_back({#name, true, ""});                                \
    } catch (const std::exception &e) {                                        \
      testResults.push_back({#name, false, e.what()});                         \
    } catch (...) {                                                            \
      testResults.push_back({#name, false, "Unknown exception"});              \
    }                                                                          \
    return true;                                                               \
  }();                                                                         \
  void test_##name()

#define ASSERT_TRUE(expr)                                                      \
  if (!(expr)) {                                                               \
    std::ostringstream oss;                                                    \
    oss << "Assertion failed: " << #expr << " at line " << __LINE__;           \
    throw std::runtime_error(oss.str());                                       \
  }

#define ASSERT_FALSE(expr) ASSERT_TRUE(!(expr))

#define ASSERT_EQ(a, b)                                                        \
  if ((a) != (b)) {                                                            \
    std::ostringstream oss;                                                    \
    oss << "Assertion failed: " << #a << " != " << #b << " at line "           \
        << __LINE__;                                                           \
    throw std::runtime_error(oss.str());                                       \
  }

// ============================================================================
// Core Tests
// ============================================================================

TEST(TaskCreation) {
  auto task =
      Task::create(1, "TestTask", []() {}, priority::HIGH, Duration{1000});

  ASSERT_EQ(task->getId(), 1);
  ASSERT_EQ(task->getName(), "TestTask");
  ASSERT_EQ(task->getPriority(), priority::HIGH);
  ASSERT_EQ(task->getStatus(), TaskStatus::Pending);
}

TEST(TaskExecution) {
  bool executed = false;
  auto task = Task::create(1, "ExecTest", [&executed]() { executed = true; });

  auto result = task->execute();

  ASSERT_TRUE(executed);
  ASSERT_TRUE(result.isSuccess());
  ASSERT_EQ(task->getStatus(), TaskStatus::Completed);
}

TEST(TaskCancellation) {
  auto task = Task::create(1, "CancelTest", []() {
    std::this_thread::sleep_for(std::chrono::seconds(1));
  });

  task->cancel();
  auto result = task->execute();

  ASSERT_EQ(result.error, TaskError::Cancelled);
  ASSERT_EQ(task->getStatus(), TaskStatus::Cancelled);
}

TEST(TaskDependencies) {
  auto task = Task::create(1, "DepTask", []() {}, priority::NORMAL,
                           Duration{1000}, {100, 200, 300});

  ASSERT_FALSE(task->areDependenciesSatisfied());

  task->markDependencyCompleted(100);
  task->markDependencyCompleted(200);
  ASSERT_FALSE(task->areDependenciesSatisfied());

  task->markDependencyCompleted(300);
  ASSERT_TRUE(task->areDependenciesSatisfied());
}

// ============================================================================
// DAG Resolver Tests
// ============================================================================

TEST(DAGResolverBasic) {
  DAGResolver resolver;

  auto task1 = Task::create(1, "Task1", []() {});
  auto task2 =
      Task::create(2, "Task2", []() {}, priority::NORMAL, Duration{1000}, {1});

  resolver.registerTask(task1);
  resolver.registerTask(task2);

  ASSERT_EQ(resolver.size(), 2);

  auto ready = resolver.getReadyTasks();
  ASSERT_EQ(ready.size(), 1);
  ASSERT_EQ(ready[0]->getId(), 1);
}

TEST(DAGResolverCycleDetection) {
  DAGResolver resolver;

  auto task1 =
      Task::create(1, "T1", []() {}, priority::NORMAL, Duration{1000}, {3});
  auto task2 =
      Task::create(2, "T2", []() {}, priority::NORMAL, Duration{1000}, {1});
  auto task3 =
      Task::create(3, "T3", []() {}, priority::NORMAL, Duration{1000}, {2});

  resolver.registerTask(task1);
  resolver.registerTask(task2);
  resolver.registerTask(task3);

  auto result = resolver.checkForCycles();
  ASSERT_TRUE(result.hasCycle);
}

TEST(DAGResolverNoCycle) {
  DAGResolver resolver;

  auto task1 = Task::create(1, "T1", []() {});
  auto task2 =
      Task::create(2, "T2", []() {}, priority::NORMAL, Duration{1000}, {1});
  auto task3 =
      Task::create(3, "T3", []() {}, priority::NORMAL, Duration{1000}, {1, 2});

  resolver.registerTask(task1);
  resolver.registerTask(task2);
  resolver.registerTask(task3);

  auto result = resolver.checkForCycles();
  ASSERT_FALSE(result.hasCycle);
}

// ============================================================================
// Lock-Free Queue Tests
// ============================================================================

TEST(LockFreeQueueBasic) {
  LockFreeQueue<int> queue(16);

  int items[] = {1, 2, 3, 4, 5};
  for (auto &item : items) {
    ASSERT_TRUE(queue.push(&item));
  }

  ASSERT_EQ(queue.size(), 5);

  auto result = queue.pop();
  ASSERT_TRUE(result.has_value());
  ASSERT_EQ(*result.value(), 5);
}

TEST(MPMCQueueBasic) {
  MPMCQueue<int> queue(16);

  ASSERT_TRUE(queue.try_push(1));
  ASSERT_TRUE(queue.try_push(2));
  ASSERT_TRUE(queue.try_push(3));

  int value;
  ASSERT_TRUE(queue.try_pop(value));
  ASSERT_EQ(value, 1);
}

// ============================================================================
// Resource Manager Tests
// ============================================================================

TEST(ResourceManagerAcquireRelease) {
  ResourceManager rm(100, 1000);

  ASSERT_TRUE(rm.tryAcquire(50, 500));
  ASSERT_EQ(rm.getAvailableCpu(), 50);
  ASSERT_EQ(rm.getAvailableMemory(), 500);

  rm.release(50, 500);
  ASSERT_EQ(rm.getAvailableCpu(), 100);
  ASSERT_EQ(rm.getAvailableMemory(), 1000);
}

TEST(ResourceManagerExceedsCapacity) {
  ResourceManager rm(100, 1000);

  ASSERT_FALSE(rm.tryAcquire(200, 500));
  ASSERT_FALSE(rm.tryAcquire(50, 2000));

  ASSERT_EQ(rm.getAvailableCpu(), 100);
  ASSERT_EQ(rm.getAvailableMemory(), 1000);
}

// ============================================================================
// Thread Pool Tests
// ============================================================================

TEST(ThreadPoolBasic) {
  ThreadPool pool(4);
  pool.start();

  std::atomic<int> counter{0};
  const int numTasks = 100;

  for (int i = 0; i < numTasks; ++i) {
    std::ostringstream oss;
    oss << "Task" << i;
    auto task = Task::create(i, oss.str(), [&counter]() {
      counter.fetch_add(1, std::memory_order_relaxed);
    });
    pool.submit(std::move(task));
  }

  pool.waitForCompletion(std::chrono::seconds(5));
  pool.stop();

  ASSERT_EQ(counter.load(), numTasks);
}

// ============================================================================
// Scheduler Tests
// ============================================================================

TEST(PrioritySchedulerBasic) {
  auto scheduler = PriorityScheduler::create(2);
  scheduler->start();

  std::atomic<int> counter{0};

  for (int i = 0; i < 10; ++i) {
    std::ostringstream oss;
    oss << "PT" << i;
    auto task = Task::create(
        i, oss.str(),
        [&counter]() { counter.fetch_add(1, std::memory_order_relaxed); },
        static_cast<Priority>(i * 10));
    scheduler->submit(std::move(task));
  }

  scheduler->waitForAll(std::chrono::seconds(5));
  scheduler->stop();

  ASSERT_EQ(counter.load(), 10);
}

TEST(SJFSchedulerBasic) {
  auto scheduler = SJFScheduler::create(2);
  scheduler->start();

  std::atomic<int> counter{0};

  for (int i = 0; i < 10; ++i) {
    std::ostringstream oss;
    oss << "ST" << i;
    auto task = Task::create(
        i, oss.str(),
        [&counter]() { counter.fetch_add(1, std::memory_order_relaxed); },
        priority::NORMAL, Duration{(10 - i) * 1000});
    scheduler->submit(std::move(task));
  }

  scheduler->waitForAll(std::chrono::seconds(5));
  scheduler->stop();

  ASSERT_EQ(counter.load(), 10);
}

TEST(RoundRobinSchedulerBasic) {
  auto scheduler = RoundRobinScheduler::create(2);
  scheduler->start();

  std::atomic<int> counter{0};

  for (int i = 0; i < 10; ++i) {
    std::ostringstream oss;
    oss << "RT" << i;
    auto task = Task::create(i, oss.str(), [&counter]() {
      counter.fetch_add(1, std::memory_order_relaxed);
    });
    scheduler->submit(std::move(task));
  }

  scheduler->waitForAll(std::chrono::seconds(5));
  scheduler->stop();

  ASSERT_EQ(counter.load(), 10);
}

// ============================================================================
// Metrics Tests
// ============================================================================

TEST(MetricsBasic) {
  Metrics::instance().reset();

  Metrics::instance().taskSubmitted();
  Metrics::instance().taskSubmitted();
  Metrics::instance().taskCompleted();
  Metrics::instance().taskFailed();

  auto stats = Metrics::instance().getStats();
  ASSERT_EQ(stats.tasksSubmitted, 2);
  ASSERT_EQ(stats.tasksCompleted, 1);
  ASSERT_EQ(stats.tasksFailed, 1);
}

// ============================================================================
// Main
// ============================================================================

int main() {
  Logger::instance().setLevel(LogLevel::Warning);

  std::cout << "\n=== Task Scheduler Unit Tests ===\n\n";

  int passed = 0, failed = 0;

  for (const auto &result : testResults) {
    if (result.passed) {
      std::cout << "[PASS] " << result.name << "\n";
      passed++;
    } else {
      std::cout << "[FAIL] " << result.name << ": " << result.message << "\n";
      failed++;
    }
  }

  std::cout << "\n=================================\n";
  std::cout << "Results: " << passed << " passed, " << failed << " failed\n";

  return failed > 0 ? 1 : 0;
}
