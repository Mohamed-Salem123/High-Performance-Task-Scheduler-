#pragma once

/**
 * @file ResourceManager.hpp
 * @brief Lock-free resource manager implementation.
 */

#include "../core/Logger.hpp"
#include "IResourceManager.hpp"
#include <atomic>
#include <iomanip>
#include <sstream>


namespace scheduler {

/**
 * @class ResourceManager
 * @brief Simulates CPU and memory resource constraints.
 */
class ResourceManager : public IResourceManager {
public:
  explicit ResourceManager(ResourceUnits totalCpu = 800,
                           ResourceUnits totalMemoryMB = 8192)
      : totalCpu_(totalCpu), totalMemory_(totalMemoryMB),
        availableCpu_(totalCpu), availableMemory_(totalMemoryMB) {
    LOG_INFO("ResourceManager initialized: {} CPU units, {} MB memory",
             totalCpu, totalMemoryMB);
  }

  [[nodiscard]] static std::shared_ptr<ResourceManager>
  create(ResourceUnits totalCpu = 800, ResourceUnits totalMemoryMB = 8192) {
    return std::make_shared<ResourceManager>(totalCpu, totalMemoryMB);
  }

  [[nodiscard]] bool tryAcquire(ResourceUnits cpuUnits,
                                ResourceUnits memoryMB) noexcept override {
    while (true) {
      const auto currentCpu = availableCpu_.load(std::memory_order_acquire);
      const auto currentMem = availableMemory_.load(std::memory_order_acquire);

      if (currentCpu < cpuUnits || currentMem < memoryMB) {
        LOG_TRACE("Resource acquisition failed: requested {} CPU, {} MB; "
                  "available {} CPU, {} MB",
                  cpuUnits, memoryMB, currentCpu, currentMem);
        return false;
      }

      if (!availableCpu_.compare_exchange_weak(
              const_cast<ResourceUnits &>(currentCpu), currentCpu - cpuUnits,
              std::memory_order_acq_rel)) {
        continue;
      }

      auto memCurrent = currentMem;
      if (!availableMemory_.compare_exchange_strong(
              memCurrent, memCurrent - memoryMB, std::memory_order_acq_rel)) {
        availableCpu_.fetch_add(cpuUnits, std::memory_order_release);
        continue;
      }

      LOG_TRACE("Resources acquired: {} CPU, {} MB", cpuUnits, memoryMB);
      return true;
    }
  }

  void release(ResourceUnits cpuUnits,
               ResourceUnits memoryMB) noexcept override {
    availableCpu_.fetch_add(cpuUnits, std::memory_order_release);
    availableMemory_.fetch_add(memoryMB, std::memory_order_release);

    LOG_TRACE("Resources released: {} CPU, {} MB", cpuUnits, memoryMB);
  }

  [[nodiscard]] ResourceUnits getTotalCpu() const noexcept override {
    return totalCpu_;
  }

  [[nodiscard]] ResourceUnits getTotalMemory() const noexcept override {
    return totalMemory_;
  }

  [[nodiscard]] ResourceUnits getAvailableCpu() const noexcept override {
    return availableCpu_.load(std::memory_order_acquire);
  }

  [[nodiscard]] ResourceUnits getAvailableMemory() const noexcept override {
    return availableMemory_.load(std::memory_order_acquire);
  }

  [[nodiscard]] bool
  hasAvailable(ResourceUnits cpuUnits,
               ResourceUnits memoryMB) const noexcept override {
    return getAvailableCpu() >= cpuUnits && getAvailableMemory() >= memoryMB;
  }

  [[nodiscard]] std::string formatStatus() const {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(1);
    oss << "CPU: " << getAvailableCpu() << "/" << totalCpu_ << " units ("
        << (100.0 * getAvailableCpu() / totalCpu_) << "%), ";
    oss << "Memory: " << getAvailableMemory() << "/" << totalMemory_ << " MB ("
        << (100.0 * getAvailableMemory() / totalMemory_) << "%)";
    return oss.str();
  }

private:
  const ResourceUnits totalCpu_;
  const ResourceUnits totalMemory_;

  alignas(64) std::atomic<ResourceUnits> availableCpu_;
  alignas(64) std::atomic<ResourceUnits> availableMemory_;
};

} // namespace scheduler
