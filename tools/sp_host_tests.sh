#!/bin/bash
# Run SmartPendant's host tests (Tests/host/run.py: ASan + UBSan) from a clean
# state. CLAUDE.md: "When verifying, delete the old binaries before rebuilding"
# - stale executables printing "all tests passed" after a failed compile have
# caused false confidence, so build/host-tests is removed first.
#
# Usage (inside WSL): tools/sp_host_tests.sh          (extra env such as
#   NVM_SEED=7 NVM_SEEDS=500 or BASELINE_REF=<ref> is passed through)
# Full log: build/host-tests.log (build/ is git-ignored)
set -u
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT" || exit 1
rm -rf build/host-tests
mkdir -p build
LOG="$ROOT/build/host-tests.log"
# run.py calls `git show` for its script baseline; the repo sits on a Windows
# drive, so git would otherwise refuse it as "dubious ownership".
git config --global --get-all safe.directory | grep -qx "$ROOT" || git config --global --add safe.directory "$ROOT"
echo "g++: $(g++ --version | head -1); baseline ref ${BASELINE_REF:-HEAD} = $(git rev-parse --short "${BASELINE_REF:-HEAD}")"
start=$(date +%s)
python3 Tests/host/run.py > "$LOG" 2>&1
rc=$?
end=$(date +%s)
echo "== run.py exit $rc, $((end-start)) s =="
echo "scripts with unchanged output: $(grep -c '^Unchanged script output' "$LOG")"
grep -iE "passed|fail|error|assert|AddressSanitizer|runtime error" "$LOG" | grep -v '^Unchanged script output' | tail -40
echo "-- last lines --"
tail -5 "$LOG"
exit $rc
