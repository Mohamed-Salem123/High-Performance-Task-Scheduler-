cmake_minimum_required(VERSION 3.20)
project(TaskScheduler VERSION 1.0.0 LANGUAGES CXX)

# ============================================================================
# C++20 Standard Configuration
# ============================================================================
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ============================================================================
# Compiler Flags
# ============================================================================
if(MSVC)
    add_compile_options(/W4 /permissive- /Zc:__cplusplus)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# ============================================================================
# Output Directories
# ============================================================================
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

# ============================================================================
# Source Files
# ============================================================================
set(CORE_HEADERS
    src/core/Types.hpp
    src/core/ITask.hpp
    src/core/Task.hpp
    src/core/DAGResolver.hpp
    src/core/Logger.hpp
    src/core/Metrics.hpp
)

set(THREADPOOL_HEADERS
    src/threadpool/LockFreeQueue.hpp
    src/threadpool/ThreadPool.hpp
)

set(SCHEDULER_HEADERS
    src/scheduler/IScheduler.hpp
    src/scheduler/SchedulerBase.hpp
    src/scheduler/PriorityScheduler.hpp
    src/scheduler/SJFScheduler.hpp
    src/scheduler/RoundRobinScheduler.hpp
)

set(RESOURCE_HEADERS
    src/resources/IResourceManager.hpp
    src/resources/ResourceManager.hpp
)

set(CLI_HEADERS
    src/cli/CLI.hpp
)

# ============================================================================
# Header-Only Library Target
# ============================================================================
add_library(task_scheduler_lib INTERFACE)
target_include_directories(task_scheduler_lib INTERFACE 
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# ============================================================================
# Main Executable
# ============================================================================
add_executable(task_scheduler src/main.cpp)
target_link_libraries(task_scheduler PRIVATE task_scheduler_lib)

if(NOT MSVC)
    target_link_libraries(task_scheduler PRIVATE pthread)
endif()

# ============================================================================
# Tests (Optional)
# ============================================================================
option(BUILD_TESTS "Build unit tests" ON)
if(BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# ============================================================================
# Benchmarks (Optional)
# ============================================================================
option(BUILD_BENCHMARKS "Build benchmarks" ON)
if(BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()

# ============================================================================
# Install Rules
# ============================================================================
install(TARGETS task_scheduler RUNTIME DESTINATION bin)
install(DIRECTORY src/ DESTINATION include/task_scheduler
    FILES_MATCHING PATTERN "*.hpp"
)
