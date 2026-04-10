/**
 * @file bench_main.cpp
 * @brief Performance benchmarks for the task scheduler.
 */

#include <chrono>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <random>
#include <sstream>
#include <vector>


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
using namespace std::chrono;

template <typename Func>
double benchmark(const std::string &name, int iterations, Func &&func) {
  std::vector<double> times;
  times.reserve(iterations);

  func();

  for (int i = 0; i < iterations; ++i) {
    auto start = high_resolution_clock::now();
    func();
    auto end = high_resolution_clock::now();

    times.push_back(
        static_cast<double>(duration_cast<microseconds>(end - start).count()));
  }

  double mean = std::accumulate(times.begin(), times.end(), 0.0) / times.size();

  std::sort(times.begin(), times.end());
  double median = times[times.size() / 2];
  double min = times.front();
  double max = times.back();
  double p99 = times[static_cast<size_t>(times.size() * 0.99)];

  std::cout << std::left << std::setw(40) << name << " | mean: " << std::right
            << std::setw(10) << std::fixed << std::setprecision(2) << mean
            << " us"
            << " | median: " << std::setw(10) << median << " us"
            << " | p99: " << std::setw(10) << p99 << " us"
            << " | min/max: " << std::setw(8) << min << "/" << std::setw(8)
            << max << " us\n";

  return mean;
}

void benchmarkLockFreeQueue() {
  std::cout << "\n=== Lock-Free Queue Benchmarks ===\n\n";

  benchmark("LockFreeQueue Push (1K items)", 100, []() {
    LockFreeQueue<int> queue(2048);
    int items[1000];
    for (int i = 0; i < 1000; ++i) {
      queue.push(&items[i]);
    }
  });

  benchmark("LockFreeQueue Pop (1K items)", 100, []() {
    LockFreeQueue<int> queue(2048);
    int items[1000];
    for (int i = 0; i < 1000; ++i) {
      queue.push(&items[i]);
    }
    for (int i = 0; i < 1000; ++i) {
      queue.pop();
    }
  });

  benchmark("MPMCQueue Push/Pop (1K items)", 100, []() {
    MPMCQueue<int> queue(2048);
    for (int i = 0; i < 1000; ++i) {
      queue.try_push(i);
    }
    int val;
    for (int i = 0; i < 1000; ++i) {
      queue.try_pop(val);
    }
  });
}

void benchmarkThreadPool() {
  std::cout << "\n=== Thread Pool Benchmarks ===\n\n";

  for (size_t threads : {1, 2, 4, 8}) {
    if (threads > std::thread::hardware_concurrency())
      continue;

    std::ostringstream name;
    name << "ThreadPool " << threads << " threads (1K empty tasks)";

    benchmark(name.str(), 10, [threads]() {
      ThreadPool pool(threads);
      pool.start();

      for (int i = 0; i < 1000; ++i) {
        std::ostringstream tn;
        tn << "BenchTask" << i;
        auto task = Task::create(i, tn.str(), []() {});
        pool.submit(std::move(task));
      }

      pool.waitForCompletion(seconds(10));
      pool.stop();
    });
  }

  benchmark("ThreadPool 4 threads (1K CPU tasks)", 5, []() {
    ThreadPool pool(4);
    pool.start();

    for (int i = 0; i < 1000; ++i) {
      std::ostringstream tn;
      tn << "CPUTask" << i;
      auto task = Task::create(i, tn.str(), []() {
        volatile int sum = 0;
        for (int j = 0; j < 10000; ++j) {
          sum += j % 17;
        }
        (void)sum;
      });
      pool.submit(std::move(task));
    }

    pool.waitForCompletion(seconds(30));
    pool.stop();
  });
}

void benchmarkSchedulers() {
  std::cout << "\n=== Scheduler Benchmarks ===\n\n";

  auto runSchedulerBenchmark = [](const std::string &name, auto &&factory) {
    benchmark(name, 5, [&factory]() {
      auto scheduler = factory();
      scheduler->start();

      std::random_device rd;
      std::mt19937 gen(rd());
      std::uniform_int_distribution<> priorityDist(0, 100);
      std::uniform_int_distribution<> durationDist(1000, 10000);

      for (int i = 0; i < 1000; ++i) {
        std::ostringstream tn;
        tn << "Task" << i;
        auto task = Task::create(
            i, tn.str(),
            []() {
              volatile int sum = 0;
              for (int j = 0; j < 1000; ++j)
                sum += j;
              (void)sum;
            },
            static_cast<Priority>(priorityDist(gen)),
            Duration{durationDist(gen)});
        scheduler->submit(std::move(task));
      }

      scheduler->waitForAll(seconds(30));
      scheduler->stop();
    });
  };

  runSchedulerBenchmark("PriorityScheduler (1K tasks, 4 threads)",
                        []() { return PriorityScheduler::create(4); });

  runSchedulerBenchmark("SJFScheduler (1K tasks, 4 threads)",
                        []() { return SJFScheduler::create(4); });

  runSchedulerBenchmark("RoundRobinScheduler (1K tasks, 4 threads)",
                        []() { return RoundRobinScheduler::create(4); });
}

void benchmarkResourceManager() {
  std::cout << "\n=== Resource Manager Benchmarks ===\n\n";

  benchmark("ResourceManager Acquire/Release (10K ops)", 100, []() {
    ResourceManager rm(10000, 100000);

    for (int i = 0; i < 10000; ++i) {
      if (rm.tryAcquire(1, 10)) {
        rm.release(1, 10);
      }
    }
  });

  benchmark("ResourceManager Contended (4 threads, 10K ops)", 20, []() {
    ResourceManager rm(1000, 10000);
    std::vector<std::thread> threads;

    for (int t = 0; t < 4; ++t) {
      threads.emplace_back([&rm]() {
        for (int i = 0; i < 2500; ++i) {
          if (rm.tryAcquire(10, 100)) {
            rm.release(10, 100);
          }
        }
      });
    }

    for (auto &t : threads) {
      t.join();
    }
  });
}

void benchmarkThroughput() {
  std::cout << "\n=== Throughput Benchmarks ===\n\n";

  for (size_t threads : {1, 2, 4, 8}) {
    if (threads > std::thread::hardware_concurrency())
      continue;

    Metrics::instance().reset();

    auto scheduler = PriorityScheduler::create(threads);
    scheduler->start();

    const int numTasks = 10000;
    auto startTime = high_resolution_clock::now();

    for (int i = 0; i < numTasks; ++i) {
      std::ostringstream tn;
      tn << "T" << i;
      auto task = Task::create(i, tn.str(), []() {
        volatile int sum = 0;
        for (int j = 0; j < 100; ++j)
          sum += j;
        (void)sum;
      });
      scheduler->submit(std::move(task));
    }

    scheduler->waitForAll(seconds(60));
    auto endTime = high_resolution_clock::now();

    scheduler->stop();

    auto elapsed = duration_cast<milliseconds>(endTime - startTime).count();
    double throughput =
        (elapsed > 0) ? (static_cast<double>(numTasks) * 1000.0 / elapsed) : 0;

    std::cout << threads << " threads: " << numTasks << " tasks in " << elapsed
              << " ms = " << std::fixed << std::setprecision(2) << throughput
              << " tasks/sec\n";
  }
}

int main() {
  Logger::instance().setLevel(LogLevel::Warning);

  std::cout << "\n";
  std::cout
      << "================================================================\n";
  std::cout
      << "        Task Scheduler Performance Benchmarks                   \n";
  std::cout
      << "================================================================\n";
  std::cout << "\nHardware threads: " << std::thread::hardware_concurrency()
            << "\n";

  benchmarkLockFreeQueue();
  benchmarkResourceManager();
  benchmarkThreadPool();
  benchmarkSchedulers();
  benchmarkThroughput();

  std::cout << "\n=== Benchmark Complete ===\n\n";

  return 0;
}
