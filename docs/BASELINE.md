# Baseline (M0) — unmodified SmartPendant

Recorded 2026-12-03. Every later milestone reports its flash/RAM against these numbers, built the same way.

## Sources

| Repository | Revision | Notes |
|---|---|---|
| `SmartPendant` | `82ede2d` (2026-11-30), version **0.046.1** | branch `feature/mcp-panel` created here, no changes yet |
| `SmartPendant/DevCore` (submodule) | `65ccb62` (2026-11-30) | |
| `reference/grblHAL-core` | `82b0a15` (2026-12-02), `GRBL_BUILD 20261129` | read-only, depth 1 |
| `reference/GRBL_MPG_DRO_BoosterPack` | `7a713d3` (2025-03-09) | read-only, depth 1 |
| `PanelMCU` | `b0bceed` | empty skeleton |

## Build environment

Windows 11 (10.0.26300), WSL 2.4.13 (kernel 5.15.167.4), dedicated distro **`Ubuntu-CNC` = Ubuntu 26.04.1 LTS**: the same OS and apt toolchain as SmartPendant's release CI (`.github/workflows/release.yml`, `runs-on: ubuntu-26.04`). That matters because only a few bytes of RAM are free, and they depend on the toolchain's newlib.

| Tool | Version |
|---|---|
| arm-none-eabi-gcc / g++ | 14.2.1 20241119 (Ubuntu package `15:14.2.rel1-1`) |
| binutils-arm-none-eabi | 2.45.50.20251209 |
| libnewlib-arm-none-eabi | 4.6.0.20260123-1 |
| libstdc++-arm-none-eabi-newlib | 15:14.2.rel1-1+29 |
| CMake | 4.2.3 (apt; ≥ 4.0.0 required, so no pip install needed) |
| Ninja / GNU Make | 1.13.2 / 4.4.1 |
| Host g++ (host tests) | 15.2.0 (Ubuntu 15.2.0-16ubuntu1) |
| clang | 21.1.8 |
| Python | 3.14.4 |
| git (in WSL) | 2.53.0 |

Distro notes: systemd is disabled in its `/etc/wsl.conf` (WSL 2.4.13 can't boot Ubuntu 26.04's systemd 259, which needs cgroup v2); the default user is root. Nothing in the build needs systemd.

## How it was built

From a clean build folder each time (the scripts delete it first):

```
# inside WSL, from the SmartPendant folder
tools/sp_build.sh Debug   build-debug      # cmake -G Ninja -DCMAKE_TOOLCHAIN_FILE=../cmake/arm_none_eabi_gcc.cmake -DCMAKE_BUILD_TYPE=Debug .. && ninja
tools/sp_build.sh Release build-release
tools/sp_host_tests.sh                     # deletes build/host-tests, then python3 Tests/host/run.py
```

From Windows (Git Bash): `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu-CNC -u root --exec bash /mnt/d/Desktop/CNC_Nexus_Firmware/SmartPendant/tools/sp_build.sh Release build-release`.

`build-debug/` and `build-release/` are excluded locally in `SmartPendant/.git/info/exclude` (the repo's `.gitignore` covers only `build`).

## Sizes

RAM is computed from section addresses (`tools/sp_size.sh`): Berkeley `bss` from `arm-none-eabi-size` also counts the 512 B `._user_heap_stack` reserve (`_Min_Stack_Size = 0x200` in `STM32F411CEUX_FLASH.ld:42`), and Berkeley `data` also counts `.init_array`/`.fini_array`, which are in flash.

| Build | text | data | bss (Berkeley) | Flash used / free (of 524,288) | `.data` | `.bss` | RAM free above the 512 B reserve | warnings |
|---|---|---|---|---|---|---|---|---|
| Debug | 263,232 | 892 | 130,152 | 264,124 / 260,164 | 868 | 129,640 | **48 B** | 0 |
| Release | 236,732 | 892 | 130,176 | 237,624 / 286,664 | 868 | 129,664 | **24 B** | 0 |

FreeRTOS heap (`ucHeap`, inside `.bss`): 64,760 B = `configTOTAL_HEAP_SIZE` (`Inc/FreeRTOSConfig.h:68`).

Differences from CLAUDE.md: it says 16 B free in Release and a 64,792 B heap; measured here with the CI toolchain: 24 B free and 64,760 B.

## Host tests

`python3 Tests/host/run.py` with g++ 15.2.0, `-fsanitize=address,undefined -fno-sanitize-recover=all`, baseline ref `HEAD` (`82ede2d`): **all passed**, 61 s, no sanitizer reports.

- regression suite, 12 groups: communication fault, status after command, probe validation and randomized bounds, status fields, host commands, tool table, Decimal32 parsing and fixed point, program streaming acknowledgement, program line number and executed line, tool change, interpreter control flow and execution budget, interpreter output callback and error reporting
- NVM over a simulated EEPROM: all checks passed, random seeds 1..3000
- USB CDC interface: passed (1,371,530 bytes received, 90,856 packets held off)
- bundled scripts: 8 of 8 with output unchanged against `HEAD`
- final line: `All P1 host checks passed`

## Reference repositories (deleted 2026-12-06 at the owner's request)

`reference/` was removed. ANALYSIS.md still cites lines in these exact revisions; to look them up again:

```
git clone https://github.com/grblHAL/core.git reference/grblHAL-core && git -C reference/grblHAL-core checkout 82b0a15
git clone https://github.com/terjeio/GRBL_MPG_DRO_BoosterPack.git reference/GRBL_MPG_DRO_BoosterPack && git -C reference/GRBL_MPG_DRO_BoosterPack checkout 7a713d3
```
