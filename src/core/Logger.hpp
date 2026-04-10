#pragma once

/**
 * @file Logger.hpp
 * @brief Thread-safe structured logging system.
 *
 * Provides a simple, efficient logging mechanism with:
 * - Multiple severity levels
 * - Timestamp and thread ID
 * - Configurable output (console, file)
 * - Lock-free fast path for disabled levels
 */

#include <atomic>
#include <chrono>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>

namespace scheduler {

/// Log severity levels
enum class LogLevel : std::uint8_t {
  Trace = 0,
  Debug = 1,
  Info = 2,
  Warning = 3,
  Error = 4,
  Critical = 5,
  Off = 6
};

/**
 * @class Logger
 * @brief Singleton logger with thread-safe structured output.
 */
class Logger {
public:
  /// Returns the singleton instance
  [[nodiscard]] static Logger &instance() {
    static Logger logger;
    return logger;
  }

  /// Sets the minimum log level
  void setLevel(LogLevel level) noexcept {
    level_.store(level, std::memory_order_release);
  }

  /// Returns the current log level
  [[nodiscard]] LogLevel getLevel() const noexcept {
    return level_.load(std::memory_order_acquire);
  }

  /// Enables/disables console output
  void setConsoleEnabled(bool enabled) noexcept {
    consoleEnabled_.store(enabled, std::memory_order_release);
  }

  /// Sets a file for log output
  void setLogFile(const std::string &path) {
    std::lock_guard lock(mutex_);
    if (fileStream_.is_open()) {
      fileStream_.close();
    }
    fileStream_.open(path, std::ios::out | std::ios::app);
  }

  /// Core logging function with pre-formatted message
  void logMessage(LogLevel level, const std::string &message) {
    // Fast path: check if level is enabled
    if (level < level_.load(std::memory_order_acquire)) {
      return;
    }

    // Format timestamp
    const auto now = std::chrono::system_clock::now();
    const auto timeT = std::chrono::system_clock::to_time_t(now);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        now.time_since_epoch()) %
                    1000;

    std::ostringstream oss;
    oss << std::put_time(std::localtime(&timeT), "%Y-%m-%d %H:%M:%S");
    oss << '.' << std::setfill('0') << std::setw(3) << ms.count();

    const auto threadId = std::this_thread::get_id();

    std::ostringstream logLine;
    logLine << "[" << oss.str() << "] "
            << "[" << levelToString(level) << "] "
            << "[thread:" << threadId << "] " << message << "\n";

    // Write to outputs
    std::lock_guard lock(mutex_);

    if (consoleEnabled_.load(std::memory_order_acquire)) {
      if (level >= LogLevel::Error) {
        std::cerr << logLine.str();
      } else {
        std::cout << logLine.str();
      }
    }

    if (fileStream_.is_open()) {
      fileStream_ << logLine.str();
      fileStream_.flush();
    }
  }

  // Convenience methods with variadic args formatting
  template <typename... Args> void trace(const char *fmt, Args &&...args) {
    if (LogLevel::Trace >= level_.load(std::memory_order_acquire)) {
      logMessage(LogLevel::Trace,
                 formatMessage(fmt, std::forward<Args>(args)...));
    }
  }

  template <typename... Args> void debug(const char *fmt, Args &&...args) {
    if (LogLevel::Debug >= level_.load(std::memory_order_acquire)) {
      logMessage(LogLevel::Debug,
                 formatMessage(fmt, std::forward<Args>(args)...));
    }
  }

  template <typename... Args> void info(const char *fmt, Args &&...args) {
    if (LogLevel::Info >= level_.load(std::memory_order_acquire)) {
      logMessage(LogLevel::Info,
                 formatMessage(fmt, std::forward<Args>(args)...));
    }
  }

  template <typename... Args> void warning(const char *fmt, Args &&...args) {
    if (LogLevel::Warning >= level_.load(std::memory_order_acquire)) {
      logMessage(LogLevel::Warning,
                 formatMessage(fmt, std::forward<Args>(args)...));
    }
  }

  template <typename... Args> void error(const char *fmt, Args &&...args) {
    if (LogLevel::Error >= level_.load(std::memory_order_acquire)) {
      logMessage(LogLevel::Error,
                 formatMessage(fmt, std::forward<Args>(args)...));
    }
  }

  template <typename... Args> void critical(const char *fmt, Args &&...args) {
    if (LogLevel::Critical >= level_.load(std::memory_order_acquire)) {
      logMessage(LogLevel::Critical,
                 formatMessage(fmt, std::forward<Args>(args)...));
    }
  }

private:
  Logger() : level_(LogLevel::Info), consoleEnabled_(true) {}

  ~Logger() {
    if (fileStream_.is_open()) {
      fileStream_.close();
    }
  }

  Logger(const Logger &) = delete;
  Logger &operator=(const Logger &) = delete;

  [[nodiscard]] static constexpr std::string_view
  levelToString(LogLevel level) noexcept {
    switch (level) {
    case LogLevel::Trace:
      return "TRACE";
    case LogLevel::Debug:
      return "DEBUG";
    case LogLevel::Info:
      return "INFO ";
    case LogLevel::Warning:
      return "WARN ";
    case LogLevel::Error:
      return "ERROR";
    case LogLevel::Critical:
      return "CRIT ";
    default:
      return "?????";
    }
  }

  // Simple format implementation using ostringstream
  template <typename T>
  static void formatArg(std::ostringstream &oss, const char *&fmt,
                        const T &arg) {
    while (*fmt) {
      if (*fmt == '{' && *(fmt + 1) == '}') {
        oss << arg;
        fmt += 2;
        return;
      }
      oss << *fmt++;
    }
  }

  static std::string formatMessage(const char *fmt) { return std::string(fmt); }

  template <typename T, typename... Args>
  static std::string formatMessage(const char *fmt, const T &first,
                                   Args &&...rest) {
    std::ostringstream oss;
    formatArg(oss, fmt, first);
    if constexpr (sizeof...(rest) > 0) {
      oss << formatMessage(fmt, std::forward<Args>(rest)...);
    } else {
      oss << fmt; // Remaining format string
    }
    return oss.str();
  }

  std::atomic<LogLevel> level_;
  std::atomic<bool> consoleEnabled_;
  std::mutex mutex_;
  std::ofstream fileStream_;
};

// Global convenience macros
#define LOG_TRACE(...) scheduler::Logger::instance().trace(__VA_ARGS__)
#define LOG_DEBUG(...) scheduler::Logger::instance().debug(__VA_ARGS__)
#define LOG_INFO(...) scheduler::Logger::instance().info(__VA_ARGS__)
#define LOG_WARNING(...) scheduler::Logger::instance().warning(__VA_ARGS__)
#define LOG_ERROR(...) scheduler::Logger::instance().error(__VA_ARGS__)
#define LOG_CRITICAL(...) scheduler::Logger::instance().critical(__VA_ARGS__)

} // namespace scheduler
