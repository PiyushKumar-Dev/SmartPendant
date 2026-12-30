# Build and flash instructions for both projects

Milestone M7, 2026-12-07. For the person who builds the firmware and puts it on the two boards.

There are two systems; each uses the operator panel board **PanelMCU** (WeAct BlackPill, STM32F411CEU6, repository https://github.com/PiyushKumar-Dev/PanelMCU, version 0.2), with its own pin map:

| System | Pendant | Panel pin map | Link pendant ↔ panel |
|---|---|---|---|
| 3.5" pendant | **SmartPendant** (BlackPill + 3.5" screen), repository https://github.com/PiyushKumar-Dev/SmartPendant, version `0.046.6-mcp` | P1 | UART cable (section 6) |
| 7" pendant | **PendantHMI** (ELECROW CrowPanel 7.0" DIS08070H, ESP32-S3), repository https://github.com/PiyushKumar-Dev/PendantHMI | P5 (MCP23017 expander) | I2C (section 8) |

Panel protocol VER 2 (19 buttons): flash PanelMCU 0.2 together with SmartPendant 0.046.6 or the current PendantHMI. A mixed pair refuses the link (`PANEL VER?`).

Building and flashing doesn't talk to the grblHAL controller. grblHAL is not changed.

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
| PlatformIO (`pio`, Python venv; the scripts expect `/opt/pio`) | Building PendantHMI (section 2.1). It downloads espressif32 9.0.0 (Arduino core 4.0) and LVGL 9.1.0 by itself. |
| `esptool` (comes with PlatformIO), or Espressif's Flash Download Tool (Windows) | Flashing the ESP32 over its USB-C port (section 7) |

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

### 2.1 PendantHMI (ESP32)

Clone PendantHMI next to `SmartPendant/` and `PanelMCU/` (its host tests use both). Inside Linux/WSL, from the `PendantHMI` folder:

```
tools/build.sh            # pio run; prints "warnings in src/: N" (must be 0), RAM and Flash
test/host/run.sh          # host tests: panel I2C reader, settings storage
../SmartPendant/tools/check_shared.sh   # the copied pendant files are identical
```

Without the script: `pio run` (also from the VS Code PlatformIO extension). The build is `.pio/build/crowpanel7/`: `bootloader.bin`, `partitions.bin`, `firmware.bin`. For a single file to flash at address 0, merge them (from that folder):

```
~/.platformio/packages/tool-esptool/esptool --chip esp32s3 merge-bin -o PendantHMI_merged.bin \
  --flash-mode keep --flash-freq keep --flash-size 4MB \
  0x0 bootloader.bin 0x8000 partitions.bin \
  0xe000 ~/.platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin \
  0x10000 firmware.bin
```

The files in `lib/PendantLogic/` are copies of SmartPendant's: change them in SmartPendant, run its host tests, copy, run `check_shared.sh` (PendantHMI `CLAUDE.md`).

### Checks before flashing

```
tools/sp_host_tests.sh        # SmartPendant host tests (run.py), must end with "All P1 host checks passed"
tools/check_shared.sh         # PanelProtocol.h identical in all three projects, the PendantHMI copies identical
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

## 7. Flash the ESP32 (PendantHMI)

The board's USB-C port is a USB serial port (CH340). Connect it to the PC; it shows as a COM port (`/dev/ttyUSB0` on Linux).

- **esptool:** `esptool --chip esp32s3 --port COM16 write-flash 0x0 PendantHMI_merged.bin` (your port). Or from the project: `pio run -t upload`.
- **Flash Download Tool** (Windows): ChipType ESP32-S3, WorkMode Develop, LoadMode UART; one row, `PendantHMI_merged.bin` at `0x0`; SPI SPEED 80MHz, SPI MODE DIO, DoNotChgBin ticked; START.
- If it waits at "Connecting"/"SYNC": hold BOOT, press and release RESET, release BOOT, start again.
- Then press RESET and open a serial monitor at 115200 baud.

**Settings survive flashing**: they are in the ESP32 flash (NVS), which `write-flash` of the merged image doesn't erase. A setting whose default changed keeps the stored value (example: Panel jog feed, 1000 stored, default now 15000: set it in SETUP). `esptool erase-flash` before writing erases all stored settings, and everything starts with its defaults.

**After flashing** (PendantHMI README, "What the serial monitor shows"):
1. The monitor shows `PSRAM: found`, the I2C scan (`0x18`, `0x42` with the panel, `0x5D`), the SD card, `settings: OK` (`settings: defaults written` on the first start), then one line per second.
2. With the panel connected: `PANEL OK` (`PANEL FLT` without the MCP23017: the selectors are invalid).
3. The grblHAL link starts only when `g` is sent in the monitor, at every start (section 8).
4. Then [TEST_PLAN.md](TEST_PLAN.md) section 8.

## 8. Wiring of the 7" system

| From | To | Signals |
|---|---|---|
| ESP32 board I2C header (IO19 SDA, IO20 SCL) | Panel BlackPill PB3 (SDA), PB10 (SCL) | I2C, address 0x42, GND to GND, under about 30 cm |
| Panel BlackPill PB8 (SCL), PB9 (SDA) | MCP23017 pins 12, 13 | I2C, address 0x20, 4.7 kΩ pull-ups to 3.3 V |
| ESP32 IO18 (TX, a pad of R12) | Teensy 4.1 pin 0 (RX), T41U5XBE "Serial" header | grblHAL MPG serial, 115200 baud, 3.3 V |
| ESP32 IO38 (RX, GPIO_D J7 pin 1) | Teensy 4.1 pin 1 (TX) | |
| ESP32 GND (J7 pin 4) | Teensy GND | |

Buttons, pendant buttons P1-P7 and selectors: [PINMAP.md](PINMAP.md) section 4. Before wiring IO38: R57 must not be fitted (TEST_PLAN 8.16). Details: PendantHMI README, "grblHAL link: Option B".
