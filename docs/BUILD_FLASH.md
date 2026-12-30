# Build and flash instructions for both projects

Milestone M7, 2026-12-07. For the person who builds the firmware and puts it on the two boards.

There are two boards, both WeAct BlackPill (STM32F411CEU6):
- **SmartPendant**: the touchscreen pendant. Repository https://github.com/PiyushKumar-Dev/SmartPendant, version `0.046.6-mcp` (panel protocol VER 2: flash PanelMCU 0.2 with it).
- **PanelMCU**: the operator panel board behind the buttons and selectors.

Nothing here talks to the grblHAL controller. grblHAL is not changed.

---

## 1. Tools

Linux or WSL (Ubuntu). The versions used for this release are in [BASELINE.md](BASELINE.md).

| Tool | Used for |
|---|---|
| `gcc-arm-none-eabi` (with newlib) | Compiling both projects |
| `cmake` (4.0 or newer), `ninja-build` | Build system |
| `g++`, `python3` | Host tests (SmartPendant `Tests/host`) |
| STM32CubeProgrammer, or `stlink-tools` (`st-flash`) | Flashing over SWD with an ST-Link |
| `dfu-util` | Optional: flashing the pendant over USB DFU (section 4.2) |

## 2. Build

Clone [PanelMCU](https://github.com/PiyushKumar-Dev/PanelMCU) next to `SmartPendant/` (the scripts look for `../PanelMCU`; set `PANELMCU_DIR` for another folder). Then, inside Linux/WSL, from the `SmartPendant` folder:

```
tools/sp_build.sh Release build-release     # SmartPendant
tools/pm_build.sh Release build-release     # PanelMCU
```

Use `Debug` and `build-debug` for a debug build. Each script does a clean build and prints the warning count and the memory use. **The warning count must be 0.**

Without the scripts:

```
cd SmartPendant        # or PanelMCU
mkdir build-release && cd build-release
cmake -G Ninja -DCMAKE_TOOLCHAIN_FILE=../cmake/arm_none_eabi_gcc.cmake -DCMAKE_BUILD_TYPE=Release ..
ninja
```

| Project | Files to flash (in the build folder) |
|---|---|
| SmartPendant | `SmartPendant_1.0.0.hex` / `SmartPendant_1.0.0.bin` (the `1.0.0` comes from CMake; the firmware version is in `Application/Version.h`) |
| PanelMCU | `PanelMCU.hex` / `PanelMCU.bin` |

**PanelMCU bench version:** add `-DPANEL_SIM=ON` to the cmake line (or `tools/pm_build.sh Release build-sim -DPANEL_SIM=ON`). It ignores the panel inputs and plays a scripted pattern, and every frame is marked SIM (the pendant shows `PANEL SIM`). **It presses Jog, Cycle Start and the aux buttons: connect it only to a controller without motors, spindle or aux loads.**

**PanelMCU pin map P5** (MCP23017 expander and the I2C link to the ESP32 HMI, [PINMAP.md](PINMAP.md) section 4): add `-DPANEL_PINMAP_P5=ON` (or `tools/pm_build.sh Release build-p5 -DPANEL_PINMAP_P5=ON`). It can be combined with `-DPANEL_SIM=ON`. Under P5 the panel USB works again, but flash over SWD all the same.

### Checks before flashing

```
tools/sp_host_tests.sh        # SmartPendant host tests (run.py), must end with "All P1 host checks passed"
tools/check_shared.sh         # PanelProtocol.h identical in both projects
```

RAM of the pendant is nearly full: the build fails at link time with `region RAM overflowed` if a change adds static RAM. Take the bytes from `configTOTAL_HEAP_SIZE` in `Inc/FreeRTOSConfig.h` and `SmartPendant.ioc` (65768 in this release).

## 3. Flash the panel (PanelMCU)

The panel's USB pins (PA11/PA12) are panel inputs (pin map option P1), so **the panel is flashed over SWD only**. Don't plug a USB cable into the panel BlackPill while it is in the panel.

1. Connect an ST-Link to the BlackPill SWD header: SWDIO, SWCLK, GND, and 3V3 (only if the board isn't powered otherwise).
2. Flash:
   ```
   STM32_Programmer_CLI -c port=SWD -w PanelMCU.hex -v -rst
   ```
   or `st-flash --reset --format ihex write PanelMCU.hex`.
3. The panel LED shows the state:

| LED | Meaning |
|---|---|
| Short flash once a second | OK, sending |
| Fast blink (10 Hz) | Starting up, inputs settling |
| Blink at 2 Hz | A selector reads a code that isn't in its table (TEST_PLAN section 2) |
| Double flash once a second | Input fault: an input the panel can't trust, e.g. a push button already active at power-on (PROTOCOL.md, flags) |
| On | UART fault. Under P5: link fault, meaning frames dropped because the ESP32 isn't reading, or the I2C target was restarted. It stays on while no ESP32 reads the panel. |

Under P5 the panel's own states come first and the link fault last. So on the bench without an ESP32:
- steady on: the panel and the expander are fine;
- double flash: a missing or unreadable MCP23017, or a button held at power-on;
- 2 Hz blink: a selector code that isn't in its table.

## 4. Flash the pendant (SmartPendant)

The pendant's USB pins (PA11/PA12) carry the panel link on this branch, and its USB-C connector is still wired to them on the board. **Never connect the pendant's USB-C to a PC while the panel cable is plugged in.**

### 4.1 SWD (recommended)

The same as section 3, with `SmartPendant_1.0.0.hex`. The panel cable may stay connected.

### 4.2 USB DFU (panel cable unplugged)

The STM32 ROM bootloader doesn't depend on the application, so USB DFU still works on this branch (ANALYSIS.md F16, corrected).

1. Switch the pendant off and **unplug the panel cable**.
2. Hold the top-edge MPG/USR button and switch the pendant on: it shows "UPDATE / Waiting for new firmware" and restarts into the ROM bootloader (CLAUDE.md, "Flashing / bootloader entry"). Older boards: BOOT0 button.
3. Connect USB-C to the PC and flash:
   ```
   dfu-util -a 0 -s 0x08000000:leave -D SmartPendant_1.0.0.bin
   ```
4. Unplug USB-C, plug the panel cable back in.

### 4.3 USART1 bootloader

The ROM bootloader also listens on USART1 (PA9/PA10, the controller UART): `stm32flash` through a USB-UART adapter, with the controller cable unplugged.

## 5. After flashing

1. Settings → General: check the panel rows (MODES.md section 7). On the first boot of this version the pendant says "Some parameters set to default": the new settings got their defaults. That is expected.
2. Settings → Info: "Panel link" must read `PANEL OK` and "Panel frames" must count up.
3. Go through [TEST_PLAN.md](TEST_PLAN.md).

## 6. Cable between pendant and panel

3-4 m (owner, 2026-12-07). 115200 baud.

| Panel BlackPill | Pendant BlackPill |
|---|---|
| PA9 (USART1 TX) | PA12 (USART6 RX) |
| GND | GND |
| PA10, not used with pin map P1 | PA11 (USART6 TX, reserved) |

- Use a twisted pair for the data line and its GND. If the cable is shielded, ground the shield at one end only.
- Route it away from VFD, spindle and motor cables.
- A corrupted frame fails its CRC and is dropped; too many lost frames make the link LOST, which stops panel motion. Noise gives a lost link, never a wrong command. TEST_PLAN section 6 checks the error counters with the spindle running.
