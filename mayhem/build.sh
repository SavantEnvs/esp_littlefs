#!/usr/bin/env bash
# mayhem/build.sh — builds the littlefs core (as vendored by esp_littlefs) with sanitizers + two libFuzzer
# harnesses (+ standalone reproducers), and the functional selftest with NORMAL flags.
# littlefs comes from the in-image cache /opt/toolchains/deps/littlefs-2.11.3 (the src/littlefs submodule
# is not in the checkout), so the build is air-gapped and re-runnable.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
cd "$SRC"

LFS=/opt/toolchains/deps/littlefs-2.11.3/src
B="$SRC/build"
mkdir -p "$B/fuzz" "$B/test"
# Silence littlefs's trace output; asserts stay ON (a failed assert on a malformed image is a finding).
DEFS="-DLFS_NO_DEBUG -DLFS_NO_WARN -DLFS_NO_ERROR"

# 1) littlefs core, sanitized + SanCov-instrumented (fuzzer-no-link: the library, not just the harness).
for f in lfs lfs_util; do
  $CC $SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link -O1 $DEFS -I"$LFS" -c "$LFS/$f.c" -o "$B/fuzz/$f.o"
done
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.cc" -o "$B/fuzz/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$B/fuzz/standalone_main.o"

# 2) harnesses: libFuzzer + standalone reproducer each.
for t in fuzz_lfs_mount fuzz_lfs_ops; do
  $CC $SANITIZER_FLAGS $DEBUG_FLAGS -O1 $DEFS -I"$LFS" -I"$SRC/mayhem" -c "$SRC/mayhem/$t.c" -o "$B/fuzz/$t.o"
  $CC $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$B/fuzz/$t.o" "$B/fuzz/lfs.o" "$B/fuzz/lfs_util.o" "$B/fuzz/lsan_off.o" -o "$SRC/$t"
  $CC $SANITIZER_FLAGS $DEBUG_FLAGS "$B/fuzz/$t.o" "$B/fuzz/standalone_main.o" "$B/fuzz/lfs.o" "$B/fuzz/lfs_util.o" "$B/fuzz/lsan_off.o" -o "$SRC/$t-standalone"
done

# 3) functional selftest, project's NORMAL flags (no sanitizers).
$CC -O2 $COVERAGE_FLAGS $DEFS -I"$LFS" -I"$SRC/mayhem" "$SRC/mayhem/lfs_selftest.c" "$LFS/lfs.c" "$LFS/lfs_util.c" -o "$B/test/lfs_selftest"

# 4) littlefs's OWN test suite (tests/*.toml via scripts/test.py), NORMAL flags, no sanitizers. Built in a writable
#    copy of the cached source (deps/ is read-only); mayhem/test.sh only runs the resulting runner.
U="$B/littlefs-upstream"
rm -rf "$U" && cp -r "$LFS" "$U"
env -u SRC make -C "$U" -j"$MAYHEM_JOBS" CC="$CC" test-runner
