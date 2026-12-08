#!/bin/bash
# Clean build of SmartPendant with CMake + Ninja, full log kept, warnings
# counted (new warnings are treated as errors to fix), then the size report.
#
# Usage (inside WSL, from the SmartPendant folder): tools/sp_build.sh <Debug|Release> <build-dir-name>
#   tools/sp_build.sh Debug build-debug
#   tools/sp_build.sh Release build-release
# Extra CMake options can follow, e.g. -DSOME_OPTION=ON
set -u
CFG="$1"; DIR="$2"; shift 2
TOOLS="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$TOOLS/.." && pwd)"
cd "$ROOT" || exit 1
rm -rf "$DIR"
mkdir -p "$DIR" && cd "$DIR" || exit 1
start=$(date +%s)
cmake -G Ninja -DCMAKE_TOOLCHAIN_FILE=../cmake/arm_none_eabi_gcc.cmake -DCMAKE_BUILD_TYPE="$CFG" "$@" .. > configure.log 2>&1
rc=$?
if [ $rc -ne 0 ]; then echo "CONFIGURE FAILED ($rc)"; tail -30 configure.log; exit $rc; fi
ninja > build.log 2>&1
rc=$?
end=$(date +%s)
echo "== $CFG ($DIR): ninja exit $rc, $((end-start)) s =="
if [ $rc -ne 0 ]; then grep -nE "error|overflow" build.log | head -40; tail -20 build.log; exit $rc; fi
echo "warnings: $(grep -c 'warning:' build.log)"
grep 'warning:' build.log | sed -E 's/^.*warning: //' | sort | uniq -c | sort -rn | head -15
bash "$TOOLS/sp_size.sh" "$DIR"
