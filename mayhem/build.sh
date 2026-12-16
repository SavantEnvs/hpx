#!/usr/bin/env bash
# mayhem/build.sh — build HPX (core, static) + its fuzz harnesses, and the functional test suite.
# Runs as `mayhem` in /mayhem. Re-runnable and air-gapped: every dependency comes from apt
# (Boost headers, hwloc, Asio) or /opt/toolchains/deps (stdexec, which HPX would FetchContent).
#
#   build/fuzz            HPX core, ASan+UBSan + SanCov, DWARF 3, HPX_DEBUG (assertions on)
#   build/fuzz-harnesses  mayhem/harnesses/*: <fuzzer> (libFuzzer) + <fuzzer>-standalone
#   build/tests           HPX core + upstream unit tests, NORMAL flags (the test.sh oracle)
#   build/tests-oracle    mayhem/harnesses/oracle_selftest.cpp against build/tests
# All under build/, which upstream's .gitignore already ignores (git clean -ffdX removes it).
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
export CC CXX
cd "$SRC"

STDEXEC_SRC=/opt/toolchains/deps/stdexec-1d58877a/src
# SanCov on the library too, so the fuzzer gets coverage feedback from HPX itself (only when a
# sanitizer runtime is linked; it provides the coverage callbacks for the -standalone binaries).
COV_FLAGS=${SANITIZER_FLAGS:+-fsanitize=fuzzer-no-link}
# UBSan's `bool` check is relaxed: input_archive loads every serialized bool with a raw memcpy
# (input_archive.hpp: endianness/type-checking flags, then every bool member), so any archive whose
# flag byte is not 0/1 trips it before parsing starts. All other UBSan checks + ASan stay halting.
FUZZ_FLAGS="$SANITIZER_FLAGS $COV_FLAGS -fno-sanitize=bool $DEBUG_FLAGS -O1"

COMMON_HPX=(
  -G Ninja
  -DHPX_WITH_DISTRIBUTED_RUNTIME=OFF -DHPX_WITH_NETWORKING=OFF
  -DHPX_WITH_MALLOC=system -DHPX_WITH_STATIC_LINKING=ON
  -DHPX_WITH_EXAMPLES=OFF -DHPX_WITH_TOOLS=OFF
  -DHPX_WITH_FETCH_STDEXEC=ON
  -DFETCHCONTENT_SOURCE_DIR_STDEXEC="$STDEXEC_SRC" -DFETCHCONTENT_FULLY_DISCONNECTED=ON
)

# 1) sanitized HPX core
cmake -S . -B build/fuzz "${COMMON_HPX[@]}" \
  -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS_DEBUG="$DEBUG_FLAGS" \
  -DHPX_WITH_TESTS=OFF -DHPX_WITH_SANITIZERS=ON \
  -DCMAKE_CXX_FLAGS="$FUZZ_FLAGS"
cmake --build build/fuzz -j"$MAYHEM_JOBS" --target hpx_core

# 2) harnesses (libFuzzer + standalone); every binary links mayhem/lsan_off.cc (LeakSanitizer off,
#    ASan/UBSan stay on), compiled with the same $SANITIZER_FLAGS
cmake -S mayhem/harnesses -B build/fuzz-harnesses -G Ninja \
  -DLSAN_OFF_SRC="$SRC/mayhem/lsan_off.cc" \
  -DHPX_DIR="$SRC/build/fuzz/lib/cmake/HPX" \
  -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS_DEBUG="$DEBUG_FLAGS" -DCMAKE_C_FLAGS_DEBUG="$DEBUG_FLAGS" \
  -DSTANDALONE_MAIN="$STANDALONE_FUZZ_MAIN" -DFUZZ_ENGINE="$LIB_FUZZING_ENGINE" \
  -DCMAKE_CXX_FLAGS="$FUZZ_FLAGS" -DCMAKE_C_FLAGS="$FUZZ_FLAGS"
cmake --build build/fuzz-harnesses -j"$MAYHEM_JOBS"

# 3) functional suite with normal flags: upstream unit tests of the modules the harnesses fuzz,
#    plus the known-answer oracle program
cmake -S . -B build/tests "${COMMON_HPX[@]}" \
  -DCMAKE_BUILD_TYPE=Release \
  -DHPX_WITH_TESTS=ON -DHPX_WITH_TESTS_UNIT=ON -DHPX_WITH_TESTS_REGRESSIONS=OFF \
  -DHPX_WITH_TESTS_BENCHMARKS=OFF -DHPX_WITH_TESTS_HEADERS=OFF -DHPX_WITH_TESTS_EXAMPLES=OFF \
  -DHPX_WITH_TESTS_EXTERNAL_BUILD=OFF \
  -DCMAKE_CXX_FLAGS="$COVERAGE_FLAGS" -DCMAKE_EXE_LINKER_FLAGS="$COVERAGE_FLAGS"
cmake --build build/tests -j"$MAYHEM_JOBS" --target \
  tests.unit.modules.serialization tests.unit.modules.ini \
  tests.unit.modules.program_options tests.unit.modules.util \
  tests.unit.modules.affinity tests.unit.modules.batch_environments \
  tests.unit.modules.string_util
cmake -S mayhem/harnesses -B build/tests-oracle -G Ninja -DBUILD_ORACLE=ON \
  -DHPX_DIR="$SRC/build/tests/lib/cmake/HPX" -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_FLAGS="$COVERAGE_FLAGS" -DCMAKE_EXE_LINKER_FLAGS="$COVERAGE_FLAGS"
cmake --build build/tests-oracle -j"$MAYHEM_JOBS"
