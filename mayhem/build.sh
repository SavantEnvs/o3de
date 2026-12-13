#!/usr/bin/env bash
# mayhem/build.sh — builds AzCore (instrumented with $SANITIZER_FLAGS + SanCov) through O3DE's own
# CMake build, plus the libFuzzer harnesses, their -standalone reproducers and the known-answer
# oracle in mayhem/fuzz (hooked in with O3DE_EXTERNAL_SUBDIRS). Re-runnable and offline once the
# Dockerfile's pre-fetch step has filled the caches under /opt/toolchains.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${SRC:=/mayhem}"
export CC CXX

# O3DE keeps its Python runtime and engine manifest under $HOME/.o3de: pin it to a fixed path.
export HOME=/opt/toolchains/o3de-home
export LY_3RDPARTY_PATH=/opt/toolchains/deps/o3de-3rdparty
DL_CACHE=/opt/toolchains/deps/o3de-downloads

cd "$SRC"
B="$SRC/build/fuzz"     # /build is gitignored upstream
mkdir -p "$B"

# Run-once driver for the -standalone reproducers (compiled as C so its symbol keeps C linkage).
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$B/standalone_main.o"

# Instrument the whole build (AzCore and its bundled third-party code) for the sanitizers and for
# libFuzzer coverage. AzCore is a shared library linked with -Wl,--no-undefined, so the sanitizer
# runtime is linked as a shared library everywhere (-shared-libsan, as upstream's own
# LY_BUILD_WITH_ADDRESS_SANITIZER does), with an rpath to the clang runtime directory.
# O3DE's profile config (optimized, AZ_ENABLE_TRACING so AZ_Assert stays in) also defines NDEBUG
# (cmake/Platform/Common/Configurations_common.cmake). -UNDEBUG comes after it on every compile line and
# keeps C assert() live in AzCore and its bundled code; the harnesses make AZ_Assert halt
# (mayhem/fuzz/assert_crash.h).
FLAGS="$SANITIZER_FLAGS $DEBUG_FLAGS -UNDEBUG"
LINK_EXE=""
LINK_SHARED=""
FUZZ_ENGINE_LINK="$LIB_FUZZING_ENGINE"
if [ -n "$SANITIZER_FLAGS" ]; then
  FLAGS="$FLAGS -fsanitize=fuzzer-no-link"
  # Directory of the clang runtime libraries, as reported by the compiler itself.
  RT_DIR="$(dirname "$($CC --rtlib=compiler-rt -print-libgcc-file-name)")"
  LINK_EXE="$SANITIZER_FLAGS -shared-libsan -Wl,-rpath,$RT_DIR"
  LINK_SHARED="$SANITIZER_FLAGS -shared-libsan"
  # The ASan runtime must be the first DT_NEEDED entry; -fsanitize=fuzzer's libstdc++ would
  # otherwise come before it. Name it explicitly at the head of every executable's link line.
  case "$SANITIZER_FLAGS" in
    *address*) LINK_EXE="-Wl,--push-state,--no-as-needed $RT_DIR/libclang_rt.asan-x86_64.so -Wl,--pop-state $LINK_EXE"
               # The driver puts -fsanitize=fuzzer's archive and -lstdc++ ahead of everything else
               # on the link line, so link the same libFuzzer archive by path instead.
               [ "$LIB_FUZZING_ENGINE" = "-fsanitize=fuzzer" ] && FUZZ_ENGINE_LINK="$RT_DIR/libclang_rt.fuzzer-x86_64.a" ;;
  esac
fi

# GNU_STRIP_TOOL=true (a no-op) turns off the post-build step that moves DWARF into side .dbg files
# (cmake/Platform/Linux/LYWrappers_linux.cmake), so the binaries keep .debug_info for triage.
cmake -S "$SRC" -B "$B" -G "Ninja Multi-Config" \
  -DLY_3RDPARTY_PATH="$LY_3RDPARTY_PATH" \
  -DLY_PACKAGE_DOWNLOAD_CACHE_LOCATION="$DL_CACHE" \
  -DLY_DISABLE_TEST_MODULES=ON \
  -DLY_STRIP_DEBUG_SYMBOLS=OFF \
  -DGNU_STRIP_TOOL=true \
  -DO3DE_SYSTEM_ALLOCATOR_USE_MALLOC=ON \
  -DO3DE_EXTERNAL_SUBDIRS="$SRC/mayhem/fuzz" \
  -DFUZZ_STANDALONE_MAIN_OBJ="$B/standalone_main.o" \
  -DFUZZ_ENGINE_LINK="$FUZZ_ENGINE_LINK" \
  -DFUZZ_LSAN_OFF_SRC="$SRC/mayhem/lsan_off.cc" \
  -DO3DE_EXTRA_C_FLAGS="$FLAGS" \
  -DO3DE_EXTRA_CXX_FLAGS="$FLAGS" \
  -DCMAKE_EXE_LINKER_FLAGS="$LINK_EXE" \
  -DCMAKE_SHARED_LINKER_FLAGS="$LINK_SHARED" \
  -DCMAKE_MODULE_LINKER_FLAGS="$LINK_SHARED"

# Upstream's AzCore unit tests (AzCore.Tests, run through AzTestRunner by mayhem/test.sh), built in a
# separate tree with the project's normal flags: no sanitizers, upstream's test modules on.
T="$SRC/build/tests"
cmake -S "$SRC" -B "$T" -G "Ninja Multi-Config" \
  -DLY_3RDPARTY_PATH="$LY_3RDPARTY_PATH" \
  -DLY_PACKAGE_DOWNLOAD_CACHE_LOCATION="$DL_CACHE" \
  -DLY_DISABLE_TEST_MODULES=OFF \
  -DLY_STRIP_DEBUG_SYMBOLS=OFF \
  -DGNU_STRIP_TOOL=true

[ "${O3DE_CONFIGURE_ONLY:-0}" = 1 ] && exit 0

# AzCore.Tests compiles as a few huge unity sources (several GB of memory each): cap the jobs at one
# per 3 GiB of the container's memory limit (cgroup v2 memory.max) so a capped build is not OOM-killed.
TEST_JOBS="$MAYHEM_JOBS"
MEM_MAX="$(cat /sys/fs/cgroup/memory.max 2>/dev/null || echo max)"
if [ "$MEM_MAX" != max ] && [ -n "$MEM_MAX" ]; then
  by_mem=$(( MEM_MAX / (3 * 1024 * 1024 * 1024) )); [ "$by_mem" -lt 1 ] && by_mem=1
  [ "$by_mem" -lt "$TEST_JOBS" ] && TEST_JOBS="$by_mem"
fi
cmake --build "$T" --config profile -j"$TEST_JOBS" --target AzCore.Tests AzTestRunner

TARGETS="o3de_oracle"
for h in json_serialization object_stream settings_registry lua_script dom_patch console config_parse compressor_stream regex; do
  TARGETS="$TARGETS o3de_${h}_fuzzer o3de_${h}_standalone"
done
# shellcheck disable=SC2086
cmake --build "$B" --config profile -j"$MAYHEM_JOBS" --target $TARGETS

# Stable paths for the Mayhemfiles (symlinks keep the $ORIGIN rpath to libAzCore.so working).
for h in json_serialization object_stream settings_registry lua_script dom_patch console config_parse compressor_stream regex; do
  ln -sf "$B/bin/profile/o3de_${h}_fuzzer" "$SRC/build/o3de_${h}_fuzzer"
  ln -sf "$B/bin/profile/o3de_${h}_standalone" "$SRC/build/o3de_${h}-standalone"
done
