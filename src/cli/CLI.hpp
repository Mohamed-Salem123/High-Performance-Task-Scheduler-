#pragma once

/**
 * @file CLI.hpp
 * @brief Command-line interface for the task scheduler.
 *
 * Provides:
 * - Argument parsing
 * - Scheduler selection
 * - Demo task generation
 * - Statistics display
 */

#include "../core/Logger.hpp"
#include "../core/Metrics.hpp"
#include "../core/Task.hpp"
#include "../core/Types.hpp"
#include "../resources/ResourceManager.hpp"
#include "../scheduler/IScheduler.hpp"
#include "../scheduler/PriorityScheduler.hpp"
#include "../scheduler/RoundRobinScheduler.hpp"
#include "../scheduler/SJFScheduler.hpp"


#include <algorithm>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>


namespace scheduler {

/**
 * @struct CLIOptions
 * @brief Parsed command-line options.
 */
struct CLIOptions {
  std::string schedulerType = "priority";
  size_t numTasks = 100;
  size_t numThreads = std::thread::hardware_concurrency();
  bool verbose = false;
  bool showHelp = false;
  std::string demoType = "simple"; // simple, dag, mixed
  size_t cpuUnits = 800;
  size_t memoryMB = 8192;
};

/**
 * @class CLI
 * @brief Command-line interface handler.
 */
class CLI {
public:
  /**
   * @brief Parses command-line arguments.
   */
  [[nodiscard]] static CLIOptions parseArgs(int argc, char *argv[]) {
    CLIOptions options;

    for (int i = 1; i < argc; ++i) {
      std::string arg = argv[i];

      if (arg == "--help" || arg == "-h") {
        options.showHelp = true;
      } else if (arg == "--scheduler" || arg == "-s") {
        if (i + 1 < argc) {
          options.schedulerType = argv[++i];
        }
      } else if (arg == "--tasks" || arg == "-t") {
        if (i + 1 < argc) {
          options.numTasks = std::stoul(argv[++i]);
        }
      } else if (arg == "--threads" || arg == "-n") {
        if (i + 1 < argc) {
          options.numThreads = std::stoul(argv[++i]);
        }
      } else if (arg == "--verbose" || arg == "-v") {
        options.verbose = true;
      } else if (arg == "--demo") {
        if (i + 1 < argc) {
          options.demoType = argv[++i];
        }
      } else if (arg == "--cpu") {
        if (i + 1 < argc) {
          options.cpuUnits = std::stoul(argv[++i]);
        }
      } else if (arg == "--memory") {
        if (i + 1 < argc) {
          options.memoryMB = std::stoul(argv[++i]);
        }
      }
    }

    return options;
  }

  /**
   * @brief Prints help message.
   */
  static void printHelp() {
    std::cout << R"(
High-Performance Distributed Task Scheduler
============================================

Usage: task_scheduler [options]

Options:
  -h, --help           Show this help message
  -s, --scheduler TYPE Scheduler type: priority, sjf, round-robin (default: priority)
  -t, --tasks N        Number of demo tasks to generate (default: 100)
  -n, --threads N      Number of worker threads (default: hardware concurrency)
  -v, --verbose        Enable verbose logging
  --demo TYPE          Demo type: simple, dag, mixed (default: simple)
  --cpu N              Total CPU units for resource simulation (default: 800)
  --memory N           Total memory MB for resource simulation (default: 8192)

Examples:
  task_scheduler --scheduler priority --tasks 50 --threads 4
  task_scheduler --scheduler sjf --demo dag --verbose
  task_scheduler --scheduler round-robin --tasks 200

)";
  }

  /**
   * @brief Creates a scheduler based on options.
   */
  [[nodiscard]] static SchedulerPtr createScheduler(const CLIOptions &options) {
    auto resourceManager =
        ResourceManager::create(static_cast<ResourceUnits>(options.cpuUnits),
                                static_cast<ResourceUnits>(options.memoryMB));

    if (options.schedulerType == "priority") {
      return PriorityScheduler::create(options.numThreads, resourceManager);
    } else if (options.schedulerType == "sjf") {
      return SJFScheduler::create(options.numThreads, resourceManager);
    } else if (options.schedulerType == "round-robin" ||
               options.schedulerType == "rr") {
      return RoundRobinScheduler::create(options.numThreads, resourceManager);
    }

    LOG_WARNING("Unknown scheduler type '{}', using priority",
                options.schedulerType.c_str());
    return PriorityScheduler::create(options.numThreads, resourceManager);
  }

  /**
   * @brief Generates demo tasks.
   */
  [[nodiscard]] static std::vector<TaskPtr>
  generateDemoTasks(const CLIOptions &options) {
    if (options.demoType == "dag") {
      return generateDAGTasks(options.numTasks);
    } else if (options.demoType == "mixed") {
      return generateMixedTasks(options.numTasks);
    }
    return generateSimpleTasks(options.numTasks);
  }

  /**
   * @brief Runs the demo with given options.
   */
  static int run(const CLIOptions &options) {
    // Configure logging
    if (options.verbose) {
      Logger::instance().setLevel(LogLevel::Debug);
    } else {
      Logger::instance().setLevel(LogLevel::Info);
    }

    printBanner();

    std::cout << "Configuration:\n";
    std::cout << "  Scheduler: " << options.schedulerType << "\n";
    std::cout << "  Tasks: " << options.numTasks << "\n";
    std::cout << "  Threads: " << options.numThreads << "\n";
    std::cout << "  Demo Type: " << options.demoType << "\n\n";

    // Create and start scheduler
    auto scheduler = createScheduler(options);
    scheduler->start();

    // Generate and submit tasks
    std::cout << "Generating " << options.numTasks << " demo tasks...\n";
    auto tasks = generateDemoTasks(options);

    std::cout << "Submitting tasks...\n";
    const auto startTime = Clock::now();

    for (auto &task : tasks) {
      scheduler->submit(std::move(task));
    }

    std::cout << "Waiting for completion...\n";
    scheduler->waitForAll();

    const auto endTime = Clock::now();
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        endTime - startTime);

    // Stop scheduler
    scheduler->stop();

    // Print results
    std::cout << "\n";
    std::cout << Metrics::instance().formatStats();
    std::cout << "\nTotal wall-clock time: " << elapsed.count() << " ms\n";

    return 0;
  }

private:
  static void printBanner() {
    std::cout << R"(
  _____         _      ____       _              _       _           
 |_   _|_ _ ___| | __ / ___|  ___| |__   ___  __| |_   _| | ___ _ __ 
   | |/ _` / __| |/ / \___ \ / __| '_ \ / _ \/ _` | | | | |/ _ \ '__|
   | | (_| \__ \   <   ___) | (__| | | |  __/ (_| | |_| | |  __/ |   
   |_|\__,_|___/_|\_\ |____/ \___|_| |_|\___|\__,_|\__,_|_|\___|_|   
                                                                     
)" << "\n";
  }

  static std::string makeTaskName(const char *prefix, size_t index) {
    std::ostringstream oss;
    oss << prefix << "_" << index;
    return oss.str();
  }

  [[nodiscard]] static std::vector<TaskPtr> generateSimpleTasks(size_t count) {
    std::vector<TaskPtr> tasks;
    tasks.reserve(count);

    std::mt19937 rng(42);
    std::uniform_int_distribution<int> priorityDist(0, 100);
    std::uniform_int_distribution<int> durationDist(1000, 50000);
    std::uniform_int_distribution<int> workDist(1, 10);

    for (size_t i = 0; i < count; ++i) {
      const auto priority = static_cast<Priority>(priorityDist(rng));
      const auto duration = Duration{durationDist(rng)};
      const auto workAmount = workDist(rng);

      auto task = Task::create(
          i, makeTaskName("Task", i),
          [workAmount]() {
            volatile int sum = 0;
            for (int j = 0; j < workAmount * 100000; ++j) {
              sum += j % 17;
            }
            (void)sum;
          },
          priority, duration);

      tasks.push_back(std::move(task));
    }

    return tasks;
  }

  [[nodiscard]] static std::vector<TaskPtr> generateDAGTasks(size_t count) {
    std::vector<TaskPtr> tasks;
    tasks.reserve(count);

    std::mt19937 rng(42);
    std::uniform_int_distribution<int> durationDist(1000, 20000);

    for (size_t i = 0; i < count; ++i) {
      std::vector<TaskId> deps;

      if (i >= 3) {
        std::uniform_int_distribution<size_t> depDist(0, i - 1);
        size_t numDeps = std::min(i, static_cast<size_t>(3));

        std::unordered_set<TaskId> depSet;
        while (depSet.size() < numDeps) {
          depSet.insert(static_cast<TaskId>(depDist(rng)));
        }
        deps.assign(depSet.begin(), depSet.end());
      }

      const auto duration = Duration{durationDist(rng)};

      auto task = Task::create(
          i, makeTaskName("DAGTask", i),
          []() {
            std::this_thread::sleep_for(std::chrono::microseconds(1000));
          },
          priority::NORMAL, duration, deps);

      tasks.push_back(std::move(task));
    }

    return tasks;
  }

  [[nodiscard]] static std::vector<TaskPtr> generateMixedTasks(size_t count) {
    std::vector<TaskPtr> tasks;
    tasks.reserve(count);

    auto simple = generateSimpleTasks(count / 2);
    auto dag = generateDAGTasks(count / 2);

    for (size_t i = 0; i < dag.size(); ++i) {
      auto newTask = Task::create(
          count / 2 + i, makeTaskName("MixedDAG", i),
          []() { std::this_thread::sleep_for(std::chrono::microseconds(500)); },
          priority::HIGH, Duration{10000});
      tasks.push_back(std::move(newTask));
    }

    for (auto &t : simple) {
      tasks.push_back(std::move(t));
    }

    std::shuffle(tasks.begin(), tasks.end(), std::mt19937{42});

    return tasks;
  }
};

} // namespace scheduler
