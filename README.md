# CNC Operator Panel for grblHAL

Smart pendant firmware with a physical machine operator panel: 12 buttons, 5 rotary selectors and a handwheel, for CNC machines that run [grblHAL](https://github.com/grblHAL).

| Version | Code | Bench and machine tests |
|---|---|---|
| `0.046.2-mcp` | Complete (milestones M0–M7) | Pending, see [docs/TEST_PLAN.md](docs/TEST_PLAN.md) |

## How it works

```mermaid
flowchart LR
    P["Operator panel<br/>12 buttons · 5 selectors · handwheel"] --> M["PanelMCU<br/>STM32F411 BlackPill"]
    M -- "cable, 115200 baud<br/>panel state at least every 20 ms" --> S["Smart Pendant<br/>STM32F411 + 3.5in touchscreen"]
    S <--> G["grblHAL controller"]
    G --> C["CNC machine"]
```

- **PanelMCU** reads the panel and sends its state over the cable. It never talks to the controller.
- **The pendant** checks every frame and turns the panel state into grblHAL commands, next to its touchscreen functions (DRO, jogging, probing, tool offsets, program sender).
- A lost cable, a bad frame or an invalid selector position never starts a movement. Reset and Feed Hold act on the first valid frame.

## Repositories

| Repository | Contents |
|---|---|
| **SmartPendant** (this one) | Pendant firmware, documentation, build and test scripts (`tools/`) |
| [PanelMCU](https://github.com/PiyushKumar-Dev/PanelMCU) | Operator panel firmware for the STM32F411 BlackPill |

The two projects share the cable protocol header `PanelProtocol.h`; `tools/check_shared.sh` checks that both copies are identical.

## Panel controls

| Control | Function |
|---|---|
| Mode selector | Mode Cancel, Single Block, Jog, MPG, ZRN (return to machine zero), Home |
| Axis selector | X, Y, Z, B, C (B and C only if the controller has them) |
| Feed override selector | 10–160 % |
| Spindle override selector | 50–125 % |
| Rapid / MPG step selector | Rapid override 25 / 50 / 100 %; in MPG mode the step 0.001 / 0.01 / 0.1 / 1.0 mm |
| Handwheel | Moves the selected axis in MPG mode |
| Jog + / Jog − | Jog the selected axis; Manual Rapid jogs at the rapid rate |
| Cycle Start, Feed Hold, Reset | Program control; Feed Hold and Reset work in every mode |
| Optional Stop, Block Delete | Toggle switches |
| Coolant | Toggle switch, flood coolant |
| Lube Inch, Tool Declamp | Controller aux outputs; Tool Declamp is refused while the spindle turns |
| E-stop | Status input only: shown on the pendant, blocks panel motion |

Every mode, button and message is described in [docs/MODES.md](docs/MODES.md).

## Safety

- **Nothing in this system is safety-rated.** The machine's own E-stop circuit must stop the machine by itself; the panel E-stop input is for monitoring only.
- The panel never bypasses a controller limit, alarm or interlock. It only asks grblHAL to do what grblHAL allows.
- Test on the bench first, then on the machine at low speed with the E-stop within reach, following [docs/TEST_PLAN.md](docs/TEST_PLAN.md).
- Known limits are listed in [docs/LIMITATIONS.md](docs/LIMITATIONS.md).

## Getting started

1. **Clone both repositories next to each other:**
   ```
   git clone https://github.com/PiyushKumar-Dev/SmartPendant.git
   git clone https://github.com/PiyushKumar-Dev/PanelMCU.git
   ```
2. **Build** (Linux or WSL with `gcc-arm-none-eabi`, CMake 4.0 or newer and Ninja), from the `SmartPendant` folder:
   ```
   tools/sp_build.sh Release build-release     # pendant
   tools/pm_build.sh Release build-release     # panel
   ```
3. **Check** before flashing:
   ```
   tools/sp_host_tests.sh                      # pendant host tests
   tools/check_shared.sh                       # protocol header identical in both projects
   ```
4. **Flash:** the panel over SWD with an ST-Link, the pendant as described in [docs/BUILD_FLASH.md](docs/BUILD_FLASH.md).
5. **Test** with [docs/TEST_PLAN.md](docs/TEST_PLAN.md).

## Documentation

| Document | Contents |
|---|---|
| [BUILD_FLASH.md](docs/BUILD_FLASH.md) | Tools, build, flashing, first start |
| [TEST_PLAN.md](docs/TEST_PLAN.md) | Step-by-step bench and machine tests |
| [MODES.md](docs/MODES.md) | What every mode, button and selector does |
| [LIMITATIONS.md](docs/LIMITATIONS.md) | Known limits and recommended controller settings |
| [PROTOCOL.md](docs/PROTOCOL.md) | Cable protocol between panel and pendant |
| [PINMAP.md](docs/PINMAP.md) | Panel wiring to the BlackPill |
| [ANALYSIS.md](docs/ANALYSIS.md) | Design analysis and decisions |
| [PENDANT_GUIDE.md](docs/PENDANT_GUIDE.md) | Pendant hardware and touchscreen functions (probing, tool offsets, tool change) |

## Credits

This project is built on the open-source [SmartPendant](https://github.com/nickshl/SmartPendant) firmware. About 90 % of the pendant code, the application and the DevCore framework, comes from the original project. This project adds the operator panel: the cable link, the panel functions, the PanelMCU firmware, their tests and documentation.

| Who | Contribution |
|---|---|
| Nicolai Shlapunov ([@nickshl](https://github.com/nickshl)), Devtronic | Original SmartPendant firmware and DevCore framework, pendant hardware |
| Vlad ([@vladm](https://github.com/vladm)) | Contributor to the original SmartPendant firmware |
| Torsten Martinsen ([@bullestock](https://github.com/bullestock)) | Contributor to the original SmartPendant firmware |
| Terje Io | grblHAL, including the data stream the pendant uses |
| Piyush Kumar ([@PiyushKumar-Dev](https://github.com/PiyushKumar-Dev)) | Operator panel: PanelMCU firmware, panel link and functions, tests, documentation |

## License

The firmware is free software under the **BSD-3-Clause license**, see [LICENSE](LICENSE); the copyright notice of the original project is kept there. The same license covers the [DevCore](DevCore/LICENSE) framework. Third-party components keep their own licenses, included in their folders:
- STM32 HAL drivers and CMSIS (STMicroelectronics) - BSD-3-Clause
- STM32 USB Device Library (STMicroelectronics) - ST SLA0044
- FreeRTOS - MIT
- FatFs (ChaN) - FatFs license (BSD-style)

The script interpreter (`Application/Little-C.cpp`, `Little-C.h`) is based on the Little C interpreter by Herbert Schildt ("Building Your Own C Interpreter", Dr. Dobb's Journal, August 1989; Osborne/McGraw-Hill books). The original code was published without an open source license, so the parts derived from it are not covered by the BSD-3-Clause license.
