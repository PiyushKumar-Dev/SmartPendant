#!/bin/bash
# Clean build of PanelMCU with CMake + Ninja; warnings in App/ are errors.
# Usage (inside WSL): tools/pm_build.sh <Debug|Release> <build-dir> [-DPANEL_SIM=ON]
# PanelMCU is expected next to SmartPendant (../PanelMCU); set PANELMCU_DIR
# to use another folder.
set -u
CFG="$1"; DIR="$2"; shift 2
ROOT="$(cd "${PANELMCU_DIR:-$(dirname "$0")/../../PanelMCU}" && pwd)"
cd "$ROOT" || exit 1
rm -rf "$DIR" && mkdir -p "$DIR" && cd "$DIR" || exit 1
cmake -G Ninja -DCMAKE_TOOLCHAIN_FILE=../cmake/arm_none_eabi_gcc.cmake -DCMAKE_BUILD_TYPE="$CFG" "$@" .. > configure.log 2>&1 || { echo "CONFIGURE FAILED"; tail -20 configure.log; exit 1; }
ninja > build.log 2>&1; rc=$?
echo "== PanelMCU $CFG $* ($DIR): ninja exit $rc =="
echo "warnings: $(grep -c 'warning:' build.log)"
if [ $rc -ne 0 ]; then grep -E "error|warning" build.log | head -30; exit $rc; fi
tail -2 build.log
exit 0
