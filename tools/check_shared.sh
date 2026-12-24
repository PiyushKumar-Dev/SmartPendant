#!/bin/bash
# Check that the files SmartPendant and PanelMCU share are identical copies.
# The two projects are separate repositories, so nothing else keeps them in
# step(docs/PROTOCOL.md: "copied verbatim and diffable"). Line endings are
# ignored: both repos store LF and check out native endings(.gitattributes).
#
# PanelMCU is expected next to SmartPendant (../PanelMCU); set PANELMCU_DIR
# to use another folder. PendantHMI (the ESP32 pendant, ../PendantHMI or
# PENDANTHMI_DIR) is checked too when it is there.
#
# Usage: tools/check_shared.sh      exit 0 - identical, 1 - differ or missing
set -u
SP="$(cd "$(dirname "$0")/.." && pwd)"
PM="${PANELMCU_DIR:-$SP/../PanelMCU}"
HMI="${PENDANTHMI_DIR:-$SP/../PendantHMI}"
rc=0
# pendant copy | other copy
PAIRS="Application/PanelProtocol.h|PanelMCU/App/PanelProtocol.h"
if [ -d "$HMI" ]; then
  for f in PanelProtocol.h PanelLinkCore.h PanelLinkCore.cpp; do
    PAIRS="$PAIRS Application/$f|PendantHMI/src/PanelLink/$f"
  done
fi
for pair in $PAIRS; do
  a="$SP/${pair%%|*}"
  case "${pair##*|}" in
    PanelMCU/*) b="$PM/${pair#*|PanelMCU/}" ;;
    *) b="$HMI/${pair#*|PendantHMI/}" ;;
  esac
  if [ ! -f "$a" ] || [ ! -f "$b" ]; then
    echo "MISSING: $a or $b"
    rc=1
  elif diff -u <(tr -d '\r' < "$a") <(tr -d '\r' < "$b") > /dev/null; then
    echo "identical: SmartPendant/${pair%%|*} = ${pair##*|}"
  else
    echo "DIFFERENT: SmartPendant/${pair%%|*} vs ${pair##*|}"
    diff -u <(tr -d '\r' < "$a") <(tr -d '\r' < "$b") | head -40
    rc=1
  fi
done
exit $rc
