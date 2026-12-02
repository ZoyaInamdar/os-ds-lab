cmake_minimum_required(VERSION 3.16)
project(os_ds_lab VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Choose build type: Debug Release RelWithDebInfo MinSizeRel" FORCE)
endif()

# Sanitizer configuration: none | ubsan | asan
set(OS_SANITIZE "none" CACHE STRING "Sanitizer mode: none, ubsan, asan")
if(NOT MSVC)
    if(OS_SANITIZE STREQUAL "ubsan")
        add_compile_options(-fsanitize=undefined -fno-omit-frame-pointer -g)
        add_link_options(-fsanitize=undefined)
        message(STATUS "Enabled UndefinedBehaviorSanitizer (UBSan)")
    elseif(OS_SANITIZE STREQUAL "asan")
        add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -g)
        add_link_options(-fsanitize=address,undefined)
        message(STATUS "Enabled AddressSanitizer and UndefinedBehaviorSanitizer (ASan/UBSan)")
    endif()
endif()

# Hardware-independent operation counting
option(OS_COUNT_OPS "Enable hardware-independent operation counters" OFF)
if(OS_COUNT_OPS)
    add_compile_definitions(OS_COUNT_OPS=1)
    message(STATUS "Enabled Operation Counting (OS_COUNT_OPS)")
endif()

# Compiler warnings
if(MSVC)
    add_compile_options(/W4 /permissive-)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# Common include directory
include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}
)

# Static libraries for each component
add_library(os_common STATIC
    src/common/common.cpp
    src/common/json.cpp
)
target_include_directories(os_common PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}
)

add_library(os_sched STATIC
    src/scheduler/scheduler.cpp
    src/scheduler/heap_scheduler.cpp
    src/scheduler/sorted_list_scheduler.cpp
    src/scheduler/avl_scheduler.cpp
    src/scheduler/round_robin_scheduler.cpp
    src/scheduler/simulator.cpp
    workloads/process_workloads.cpp
)
target_include_directories(os_sched PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(os_sched PUBLIC os_common)

add_library(os_alloc STATIC
    src/allocator/allocator.cpp
    src/allocator/free_list_allocator.cpp
    src/allocator/buddy_allocator.cpp
    src/allocator/bitmap_allocator.cpp
    workloads/alloc_workloads.cpp
)
target_include_directories(os_alloc PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(os_alloc PUBLIC os_common)

add_library(os_paging STATIC
    src/paging/page_replacer.cpp
    src/paging/fifo_replacer.cpp
    src/paging/lru_replacer.cpp
    src/paging/mru_replacer.cpp
    src/paging/clock_replacer.cpp
    src/paging/optimal_replacer.cpp
    src/paging/paging_simulation.cpp
    workloads/paging_workloads.cpp
)
target_include_directories(os_paging PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(os_paging PUBLIC os_common)

add_library(os_deadlock STATIC
    src/deadlock/deadlock_detector.cpp
    src/deadlock/adj_list_detector.cpp
    src/deadlock/adj_matrix_detector.cpp
    src/deadlock/bankers_algorithm.cpp
    workloads/deadlock_workloads.cpp
)
target_include_directories(os_deadlock PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(os_deadlock PUBLIC os_common)

add_library(os_integration STATIC
    src/integration/integrated_simulation.cpp
)
target_include_directories(os_integration PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(os_integration PUBLIC
    os_sched
    os_alloc
    os_paging
    os_deadlock
)

add_library(os_trace STATIC
    src/trace/trace_runner.cpp
)
target_include_directories(os_trace PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(os_trace PUBLIC
    os_common
    os_sched
    os_alloc
    os_paging
    os_deadlock
)

add_library(os_adversary STATIC
    src/adversary/paging_adversary.cpp
    src/adversary/allocator_adversary.cpp
    src/adversary/scheduler_adversary.cpp
)
target_include_directories(os_adversary PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(os_adversary PUBLIC
    os_common
    os_sched
    os_alloc
    os_paging
    os_deadlock
)

add_library(os_analysis STATIC
    src/analysis/mattson.cpp
    src/analysis/features.cpp
    src/analysis/recommender.cpp
)
target_include_directories(os_analysis PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(os_analysis PUBLIC
    os_common
    os_sched
    os_alloc
    os_paging
    os_deadlock
)

# Executables
add_executable(os_tests
    tests/test_main.cpp
    tests/test_smoke.cpp
    tests/test_paging.cpp
    tests/test_scheduler.cpp
    tests/test_allocator.cpp
    tests/test_deadlock.cpp
    tests/test_integration.cpp
    tests/test_trace.cpp
    tests/test_adversary.cpp
    tests/test_opcount.cpp
    tests/test_analysis.cpp
)
target_link_libraries(os_tests PRIVATE
    os_analysis
    os_adversary
    os_trace
    os_integration
    os_sched
    os_alloc
    os_paging
    os_deadlock
)

add_executable(os_bench
    harness/main.cpp
)
target_link_libraries(os_bench PRIVATE
    os_analysis
    os_integration
    os_sched
    os_alloc
    os_paging
    os_deadlock
)

add_executable(os_cli
    cli/main.cpp
)
target_link_libraries(os_cli PRIVATE
    os_analysis
    os_adversary
    os_trace
    os_integration
    os_sched
    os_alloc
    os_paging
    os_deadlock
)
