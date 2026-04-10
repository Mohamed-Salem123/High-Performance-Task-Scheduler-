cmake_minimum_required(VERSION 3.20)

# Test executable
add_executable(tests
    test_main.cpp
)

target_link_libraries(tests PRIVATE task_scheduler_lib)

if(NOT MSVC)
    target_link_libraries(tests PRIVATE pthread)
endif()

# Register with CTest
add_test(NAME TaskSchedulerTests COMMAND tests)
