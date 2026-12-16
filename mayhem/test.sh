#!/usr/bin/env bash
# mayhem/test.sh — run HPX's own unit tests for the modules the fuzz targets reach
# (serialization, ini, program_options, util, string_util, affinity, batch_environments), built by
# mayhem/build.sh with normal flags in build/tests, plus a known-answer oracle
# (build/tests-oracle/oracle_selftest) whose output is diffed against golden values. Emits a CTRF report; exit 0 iff nothing failed.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"
: "${SRC:=/mayhem}"
cd "$SRC"

emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

ORACLE=build/tests-oracle/oracle_selftest
if [ ! -d build/tests ] || [ ! -x "$ORACLE" ]; then
  echo "test.sh: build/tests or $ORACLE missing — mayhem/build.sh must build them" >&2
  emit_ctrf "cmake-ctest" 0 1 0
  exit 1
fi

passed=0; failed=0

# 1) upstream unit tests (ctest) of the modules the fuzz targets reach. affinity covers
#    parse_affinity_options (the `affinity` target), batch_environments covers parse_slurm_environment
#    and parse_slurm_nodelist (the `batch-environment` target). affinity.numa_balanced_affinity runs
#    parse_affinity_options against the HWLOC_SYNTHETIC topology its ctest property sets, so it does not
#    depend on the host's CPUs.
#    string_util covers the tokenizer and escaped_list_separator that split_unix (the `program-options`
#    target) is built on, and string_util::split used by ini.cpp and slurm_environment.cpp.
log=$(mktemp)
(cd build/tests && ctest -j"$MAYHEM_JOBS" --output-on-failure \
   -R '^tests\.unit\.modules\.(serialization|ini|program_options|util|string_util|affinity|batch_environments)\.') 2>&1 | tee "$log"
total=$(sed -nE 's/.*tests passed, ([0-9]+) tests? failed out of ([0-9]+).*/\2/p' "$log" | tail -1)
nfail=$(sed -nE 's/.*tests passed, ([0-9]+) tests? failed out of ([0-9]+).*/\1/p' "$log" | tail -1)
if [ -z "$total" ] || [ "$total" -eq 0 ]; then
  echo "test.sh: ctest ran no tests" >&2
  failed=$((failed + 1))
else
  passed=$((passed + total - nfail)); failed=$((failed + nfail))
fi
rm -f "$log"

# 2) known-answer oracle: each expected line is one test
expected=(
  "serialization: a=1,2,3, bc= xyz=-7,42,"
  "truncated: rejected"
  "ini: path=/opt/x/lib n=17 k=fb m=17 missing=dflt"
  "po: words=7 level=5 name=hello world inputs=[a][b c]"
  "po-bad: rejected"
  "sed: ok=1 search=foo replace=bar applied=bXd"
  "glob: a.*b.\\.c"
)
out=$("$ORACLE" 2>&1) || echo "test.sh: oracle exited non-zero" >&2
echo "$out"
for line in "${expected[@]}"; do
  if grep -qxF -- "$line" <<<"$out"; then
    passed=$((passed + 1))
  else
    echo "FAIL: expected oracle line: $line" >&2
    failed=$((failed + 1))
  fi
done

emit_ctrf "cmake-ctest+oracle" "$passed" "$failed" 0
