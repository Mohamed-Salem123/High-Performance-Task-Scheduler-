cmake_minimum_required(VERSION 3.20)

# Benchmark executable
add_executable(benchmarks
    bench_main.cpp
)

target_link_libraries(benchmarks PRIVATE task_scheduler_lib)

if(NOT MSVC)
    target_link_libraries(benchmarks PRIVATE pthread)
endif()
