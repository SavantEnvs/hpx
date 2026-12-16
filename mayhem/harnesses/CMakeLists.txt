# Builds the HPX fuzz harnesses against an HPX build tree (HPX_DIR).
# Each harness yields a libFuzzer binary and a run-once -standalone reproducer.
cmake_minimum_required(VERSION 3.18)
project(hpx_fuzz C CXX)

find_package(HPX REQUIRED)

set(FUZZ_ENGINE "-fsanitize=fuzzer" CACHE STRING "libFuzzer link flag")
set(STANDALONE_MAIN "" CACHE FILEPATH "run-once driver (C source)")
set(HARNESSES fuzz_serialization fuzz_ini fuzz_program_options fuzz_patterns
    fuzz_affinity fuzz_batch_env
    CACHE STRING "harnesses to build")

option(BUILD_ORACLE "build the known-answer oracle for test.sh" OFF)
if(BUILD_ORACLE)
  add_executable(oracle_selftest oracle_selftest.cpp)
  target_link_libraries(oracle_selftest PRIVATE HPXInternal::hpx_core)
  target_compile_definitions(oracle_selftest PRIVATE HPX_MODULE_STATIC_LINKING)
  return()
endif()

set(LSAN_OFF_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../lsan_off.cc" CACHE FILEPATH "LSan-off hook")
add_library(lsan_off OBJECT ${LSAN_OFF_SRC})
add_library(standalone_main OBJECT ${STANDALONE_MAIN})
set_source_files_properties(${STANDALONE_MAIN} PROPERTIES LANGUAGE C)

foreach(h ${HARNESSES})
  add_executable(${h} ${h}.cpp $<TARGET_OBJECTS:lsan_off>)
  target_link_libraries(${h} PRIVATE HPXInternal::hpx_core)
  target_compile_definitions(${h} PRIVATE HPX_MODULE_STATIC_LINKING)
  target_link_options(${h} PRIVATE ${FUZZ_ENGINE})

  add_executable(${h}-standalone ${h}.cpp $<TARGET_OBJECTS:lsan_off>
                                 $<TARGET_OBJECTS:standalone_main>)
  target_link_libraries(${h}-standalone PRIVATE HPXInternal::hpx_core)
  target_compile_definitions(${h}-standalone PRIVATE HPX_MODULE_STATIC_LINKING)
endforeach()
