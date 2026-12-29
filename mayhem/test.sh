#!/usr/bin/env bash
# mayhem/test.sh — RUNS littlefs's upstream test suite (scripts/test.py) and the known-answer selftest, both built by build.sh (normal flags).
# Asserts behavior: upstream's suite checks exact results per permutation; a neutered runner prints no `done:` line.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SRC:=/mayhem}"
cd "$SRC"
# emit_ctrf <tool> <passed> <failed> [skipped] [pending] [other]
# Writes a CTRF report (file + stdout `CTRF {...}` marker) and returns non-zero iff failed>0.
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

# 1) littlefs's own upstream suite (tests/*.toml, driven by scripts/test.py), built by build.sh with normal flags.
U="$SRC/build/littlefs-upstream"
[ -x "$U/runners/test_runner" ] || { echo "missing $U/runners/test_runner (mayhem/build.sh must build it)" >&2; exit 2; }
uout="$(cd "$U" && ./scripts/test.py runners/test_runner -j"$(nproc)" 2>&1)"; urc=$?
echo "$uout" | tail -n 40
# `found 20 suites, 196 cases, P/T permutations` -> permutations that do not apply to this geometry are skipped.
found_perms=$(printf '%s\n' "$uout" | sed -n 's|^found .* \([0-9][0-9]*\)/\([0-9][0-9]*\) permutations.*|\1 \2|p' | head -1)
done_line=$(printf '%s\n' "$uout" | sed -n 's|^done: \([0-9][0-9]*\)/\([0-9][0-9]*\) passed, \([0-9][0-9]*\)/\([0-9][0-9]*\) failed.*|\1 \2 \3|p' | tail -1)
passed=0; failed=0; skipped=0
if [ -n "$done_line" ] && [ -n "$found_perms" ]; then
  read -r up utotal uf <<<"$done_line"
  read -r _ ftotal <<<"$found_perms"
  passed=$up; failed=$uf; skipped=$(( ftotal - utotal ))
  # a truncated run (fewer permutations than the suite has) must not pass
  [ "$up" -ge 10000 ] || failed=$((failed + 1))
else
  failed=$((failed + 1))
fi
[ "$urc" -eq 0 ] || failed=$((failed + 1))

# 2) the agent's own known-answer selftest of the in-RAM block device the harnesses use (an addition, not the oracle).
T="$SRC/build/test/lfs_selftest"
[ -x "$T" ] || { echo "missing $T (mayhem/build.sh must build it)" >&2; exit 2; }
out="$("$T" 2>&1)"; rc=$?
echo "$out"
sp=$(printf '%s\n' "$out" | grep -c '^PASS ')
sf=$(printf '%s\n' "$out" | grep -c '^FAIL ')
expected=24
[ "$rc" -eq 0 ] || sf=$((sf + 1))
[ "$sp" -eq "$expected" ] || sf=$((sf + 1))
emit_ctrf "littlefs-test-runner+selftest" "$((passed + sp))" "$((failed + sf))" "$skipped"
