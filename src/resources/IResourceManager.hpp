#pragma once

/**
 * @file IResourceManager.hpp
 * @brief Abstract interface for resource management.
 *
 * Defines the contract for resource acquisition and release,
 * enabling pluggable resource management strategies.
 */

#include "../core/Types.hpp"

namespace scheduler {

/**
 * @class IResourceManager
 * @brief Interface for managing computational resources.
 *
 * Implementations track available CPU and memory resources,
 * allowing tasks to request and release resources atomically.
 */
class IResourceManager {
public:
  virtual ~IResourceManager() = default;

  /**
   * @brief Attempts to acquire resources.
   * @param cpuUnits Number of CPU units to acquire
   * @param memoryMB Memory in MB to acquire
   * @return true if resources were acquired, false if unavailable
   */
  [[nodiscard]] virtual bool tryAcquire(ResourceUnits cpuUnits,
                                        ResourceUnits memoryMB) noexcept = 0;

  /**
   * @brief Releases previously acquired resources.
   * @param cpuUnits Number of CPU units to release
   * @param memoryMB Memory in MB to release
   */
  virtual void release(ResourceUnits cpuUnits,
                       ResourceUnits memoryMB) noexcept = 0;

  /**
   * @brief Returns the total CPU units available.
   */
  [[nodiscard]] virtual ResourceUnits getTotalCpu() const noexcept = 0;

  /**
   * @brief Returns the total memory in MB available.
   */
  [[nodiscard]] virtual ResourceUnits getTotalMemory() const noexcept = 0;

  /**
   * @brief Returns the currently available CPU units.
   */
  [[nodiscard]] virtual ResourceUnits getAvailableCpu() const noexcept = 0;

  /**
   * @brief Returns the currently available memory in MB.
   */
  [[nodiscard]] virtual ResourceUnits getAvailableMemory() const noexcept = 0;

  /**
   * @brief Checks if resources are available without acquiring.
   * @param cpuUnits Number of CPU units needed
   * @param memoryMB Memory in MB needed
   * @return true if resources are available
   */
  [[nodiscard]] virtual bool
  hasAvailable(ResourceUnits cpuUnits,
               ResourceUnits memoryMB) const noexcept = 0;

protected:
  IResourceManager() = default;
};

} // namespace scheduler
