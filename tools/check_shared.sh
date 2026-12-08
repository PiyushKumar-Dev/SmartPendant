#!/bin/bash
# Check that the files SmartPendant and PanelMCU share are identical copies.
# The two projects are separate repositories, so nothing else keeps them in
# step(docs/PROTOCOL.md: "copied verbatim and diffable"). Line endings are
# ignored: both repos store LF and check out native endings(.gitattributes).
#
# PanelMCU is expected next to SmartPendant (../PanelMCU); set PANELMCU_DIR
# to use another folder.
#
# Usage: tools/check_shared.sh      exit 0 - identical, 1 - differ or missing
set -u
SP="$(cd "$(dirname "$0")/.." && pwd)"
PM="${PANELMCU_DIR:-$SP/../PanelMCU}"
rc=0
# pendant copy | panel copy
for pair in "Application/PanelProtocol.h|App/PanelProtocol.h"; do
  a="$SP/${pair%%|*}"
  b="$PM/${pair##*|}"
  if [ ! -f "$a" ] || [ ! -f "$b" ]; then
    echo "MISSING: $a or $b"
    rc=1
  elif diff -u <(tr -d '\r' < "$a") <(tr -d '\r' < "$b") > /dev/null; then
    echo "identical: SmartPendant/${pair%%|*} = PanelMCU/${pair##*|}"
  else
    echo "DIFFERENT: SmartPendant/${pair%%|*} vs PanelMCU/${pair##*|}"
    diff -u <(tr -d '\r' < "$a") <(tr -d '\r' < "$b") | head -40
    rc=1
  fi
done
exit $rc
