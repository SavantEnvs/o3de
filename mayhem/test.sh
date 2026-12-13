#!/usr/bin/env bash
# mayhem/test.sh — runs upstream's AzCore unit tests (AzCore.Tests through AzTestRunner, exactly the
# command and gtest filter upstream's ctest registration uses, cmake/LYTestWrappers.cmake), built by
# mayhem/build.sh in build/tests with the project's normal flags. Then the known-answer oracle
# (mayhem/fuzz/oracle.cpp, built with the fuzz flags) checks the paths the harnesses drive on fixed
# inputs: JSON serialization, ObjectStream XML, Settings Registry patching, a ZLib CompressorStream
# round trip, the INI and command-line parsers, AZStd::regex and the sandboxed Lua ScriptContext of the
# lua_script target. CTRF counts are gtest's own (from its XML report) plus one per oracle line.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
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

# Upstream's suite. Disabled tests (gtest DISABLED_) are counted as skipped; nothing else is excluded.
RUNNER="$SRC/build/tests/bin/profile/AzTestRunner"
SUITE="$SRC/build/tests/bin/profile/libAzCore.Tests.so"
XML="$(mktemp "${TMPDIR:-/tmp}/azcore-tests.XXXXXX.xml")"
rm -f "$XML"
if [ ! -x "$RUNNER" ] || [ ! -f "$SUITE" ]; then
  echo "missing $RUNNER or $SUITE (run mayhem/build.sh)" >&2
  emit_ctrf "googletest" 0 1
  exit 1
fi
"$RUNNER" "$SUITE" AzRunUnitTests "--gtest_output=xml:$XML" \
  "--gtest_filter=-*SUITE_smoke*:*SUITE_periodic*:*SUITE_benchmark*:*SUITE_sandbox*:*SUITE_awsi*" \
  --platform minimal > "${TMPDIR:-/tmp}/azcore-tests.log" 2>&1
rc=$?
grep -E '^\[  (FAILED|PASSED)  \]|tests from .* test suites ran' "${TMPDIR:-/tmp}/azcore-tests.log" || true
root="$(grep -m1 -o '<testsuites [^>]*>' "$XML" 2>/dev/null)"
attr() { sed -n "s/.* $1=\"\([0-9]*\)\".*/\1/p" <<<"$root"; }
g_total="$(attr tests)"; g_fail="$(attr failures)"; g_err="$(attr errors)"; g_dis="$(attr disabled)"
g_skip="$(grep -c '<skipped' "$XML" 2>/dev/null)"; g_skip="${g_skip:-0}"
if [ -z "$g_total" ] || [ "$g_total" -lt 1000 ]; then
  echo "FAIL: AzCore.Tests wrote no usable report (rc=$rc, tests='${g_total}')"
  g_total=1; g_fail=1; g_err=0; g_dis=0; g_skip=0
elif [ "$rc" -ne 0 ] && [ $(( g_fail + g_err )) -eq 0 ]; then
  echo "FAIL: AzTestRunner exited $rc with no failed test"
  g_err=1
fi
g_failed=$(( g_fail + g_err ))
g_skipped=$(( g_dis + g_skip ))
g_passed=$(( g_total - g_failed - g_skipped ))
[ "$g_passed" -lt 0 ] && g_passed=0
echo "AzCore.Tests: $g_total tests, $g_passed passed, $g_failed failed, $g_skipped skipped/disabled"

# Known-answer oracle.
ORACLE="$SRC/build/fuzz/bin/profile/o3de_oracle"
if [ ! -x "$ORACLE" ]; then
  echo "missing $ORACLE (run mayhem/build.sh)" >&2
  emit_ctrf "googletest+o3de-oracle" "$g_passed" $(( g_failed + 1 )) "$g_skipped"
  exit 1
fi
OUT="$("$ORACLE" 2>/dev/null)"

expected=(
  "json_parse 1"
  "json_load_ok 1"
  "json_int 42"
  "json_float 2.50"
  "json_bool 1"
  "json_string hello"
  "json_list 5 14"
  "json_position 1.0 2.0 3.0"
  "json_table 3.25"
  "json_inner in 7 2"
  "json_inners 1 nine"
  "objstream_xml 1 1"
  "objstream_values 42 hello 5 in"
  "setreg 1 5 1 y 0 absent"
  "compress_zlib 1 76"
  "compress_plain -"
  "config_ini 1 :key1=value1;Section A:key2=value two;Section A:novalue=;"
  "cmdline 1 town 60 2 2 extra"
  "regex 1 1 item 1234 1"
  "regex_bad 0"
  "lua_math 1 3.0 abcd"
  "lua_sandbox 0 0 0 0 1"
)
passed=0; failed=0
for line in "${expected[@]}"; do
  if grep -qxF -- "$line" <<<"$OUT"; then
    passed=$((passed + 1))
  else
    failed=$((failed + 1)); echo "FAIL: expected '$line'"
  fi
done
echo "$OUT"
emit_ctrf "googletest+o3de-oracle" $(( g_passed + passed )) $(( g_failed + failed )) "$g_skipped"
