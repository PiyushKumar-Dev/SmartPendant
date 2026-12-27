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
  # The pendant logic the ESP32 uses unchanged
  for f in PanelProtocol.h PanelLinkCore.h PanelLinkCore.cpp PanelCtrl.h PanelCtrl.cpp IPanelMachine.h \
           GrblComm.h GrblComm.cpp FramedUart.h FramedUart.cpp Little-C.h Little-C.cpp NVM.h NVM.cpp Version.h; do
    PAIRS="$PAIRS Application/$f|PendantHMI/lib/PendantLogic/$f"
  done
  # The DevCore files it needs, unchanged(the RTOS wrapper is ported, not shared)
  for f in Framework/AppTask.h Framework/AppTask.cpp Framework/Result.h Interfaces/IUart.h \
           Math/Decimal32.h Math/Crc32.h Math/Crc32.cpp; do
    PAIRS="$PAIRS DevCore/$f|PendantHMI/lib/DevCore/$f"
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
