#!/usr/bin/env bash
shopt -s nullglob
cd "$(dirname "$0")/.."
loc() { [ $# -eq 0 ] && { echo 0; return; }; cat "$@" | wc -l | tr -d ' '; }

zoya=$(loc src/scheduler/* include/scheduler/* workloads/process_workloads.* \
  src/integration/* include/integration/* src/trace/* include/trace/* \
  src/adversary/scheduler_adversary.cpp include/adversary/scheduler_adversary.hpp \
  tests/test_scheduler.cpp tests/test_integration.cpp tests/test_trace.cpp)

shravani=$(loc src/allocator/* include/allocator/* workloads/alloc_workloads.* \
  src/common/* include/common/* CMakeLists.txt \
  src/adversary/allocator_adversary.cpp include/adversary/allocator_adversary.hpp \
  tests/test_allocator.cpp tests/test_smoke.cpp tests/test_opcount.cpp)

ishita=$(loc src/paging/* include/paging/* workloads/paging_workloads.* \
  src/analysis/mattson.cpp include/analysis/mattson.hpp harness/* \
  src/adversary/paging_adversary.cpp include/adversary/paging_adversary.hpp \
  tests/test_paging.cpp tests/test_analysis.cpp tests/test_adversary.cpp)

harsh=$(loc src/deadlock/* include/deadlock/* workloads/deadlock_workloads.* cli/* \
  src/analysis/features.cpp include/analysis/features.hpp \
  src/analysis/recommender.cpp include/analysis/recommender.hpp \
  tests/test_deadlock.cpp)

printf "Zoya     %6s lines\nShravani %6s lines\nIshita   %6s lines\nHarsh    %6s lines\n" \
  "$zoya" "$shravani" "$ishita" "$harsh"
echo "web/index.html: $(wc -l < web/index.html) lines (split by view as above)"