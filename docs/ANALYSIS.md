# M1 — Analysis and plan

Milestone M1 (read-only, no code changed). Written 2026-12-03 against the revisions in [BASELINE.md](BASELINE.md): SmartPendant `82ede2d` (v0.046.1), grblHAL core `82b0a15`, GRBL_MPG_DRO_BoosterPack `7a713d3`.

How to read the references:
- Plain paths are inside `SmartPendant/`.
- `grblHAL:` means `reference/grblHAL-core/`.
- `BoosterPack:` means `reference/GRBL_MPG_DRO_BoosterPack/Firmware/RP2040/src/`.
- Line numbers are for the revisions above.

**Controller outputs:** `docs/controller/` holds only its README so far. Every item in the support matrix (section 8) that depends on `$I`, `$$` or `?` is marked PENDING.

---

## 0. Owner answers (2026-12-04): M1 approved

The owner answered the M1 questions on 2026-12-04. The answers replace the proposals below where they differ.

| Question | Answer | Effect |
|---|---|---|
| USB (options A, B, C) | **B: USB is removed.** PA11/PA12 become the panel link. Nobody connects the pendant to a PC over USB. | One build, no two-build configuration. N8 and the "flag off still builds the USB version" requirement (§5.2, M4) are dropped: the `.ioc` and the generated files describe the panel build, with no `#if` guards (section 6.1). USB files stay on disk, unreferenced (rule: don't delete files). |
| N6: machine interlock for Tool Declamp | "Will clarify later" | Open. Tool Declamp stays **disabled by default** until the owner confirms the interlock and the output it drives. |
| Panel link cable | PA11/PA12 through a shielded cable | Cable length and routing still unknown (PINMAP). |
| Switch contacts | E-stop status contact is **NC**; all other buttons and switches are **NO** | B0 reads "active" when its contact opens, so a broken wire also reads as E-stop (PINMAP). |
| Input voltage | Handled in the hardware design | The firmware assumes the levels reach the MCU within its ratings. |
| MPG | 100 pulses per turn, 5 V, A and B outputs | ×4 decoding gives 400 counts per turn. `PANEL_MPG_COUNTS_PER_DETENT` stays 4 if the wheel has 100 detents; VERIFY on the wheel. |
| Aux outputs | "aux outputs 1" | Unclear: one aux output in total, or "use output 1"? Asked again in the M2 report. Until then: Lube Inch on port 0, Tool Declamp disabled. |
| Defaults list | No change requested | Defaults stay in effect; any can still be changed. |
| Controller outputs (`$I`, `$$`, `?`) | Not supplied yet | Section 8 stays PENDING. |

**Answers of 2026-12-06** (MODES.md is updated once the open points below are settled):

| Item | Answer | Status |
|---|---|---|
| N6 interlock | The machine has no hardware interlock. Wanted: Tool Declamp works only after grblHAL confirms the spindle is stopped; the same for Tool Clamp. | Accepted as a **software interlock in the pendant**. Its limits were explained to the owner. Open: separate clamp output? Spin-down delay? |
| Overrides, coolant, toggles only in control (N1) | "Should work in all modes" | Needs the N1 alternative: poll `?` while the link is UP. `$B` (Block Delete) still needs control. Explained to the owner, awaiting OK. |
| Cycle Start routing (N2) | OK | Confirmed |
| Controller error → "press Reset" (N5) | OK | Confirmed |
| Lube / Declamp momentary, blocked in a program, Lube IDLE-only | OK | Confirmed |
| Declamp needs spindle off or 0 RPM | Yes, confirmed by grblHAL | Confirmed |
| Manual Rapid | Jog at the rate of the **rapid override selector** (not always maximum) | Changed: jog feed = axis max × 25/50/100 %. grblHAL doesn't scale jogs itself (F20). Selector position 4: open. |
| ZRN continues after release | OK | Confirmed |
| MPG steps | OK | Confirmed |
| `$40`, `$22`, `$10` recommendations | Owner manages them | Confirmed |
| Auto control, Reset long-press; settings placement | Asked for an explanation | Explained, awaiting answer |
| Build PC (WSL, git at the top folder) | "Check with sir" | Open |

**Second answer of 2026-12-06:** "1. A, and for the others go for what matches best; stop only for something important." Decisions taken on that basis:

| Item | Decision |
|---|---|
| Panel pins | **P1** (PINMAP.md 2.2), confirmed. M2 gate passed. |
| Selector code tables | Standard reflected binary Gray code per switch, in one config table. VERIFY at commissioning. |
| Spindle interlock (software, in the pendant) | Declamp only when grblHAL reports spindle off, **and** actual RPM 0 if reported, **and** a spin-down wait after spindle off (`PANEL_DECLAMP_DELAY_MS`, default 5000 ms). Clamp = output off: always allowed and sent at once. LIMITATIONS states that this is not a safety interlock. |
| Aux ports | Lube 0, Declamp 1 (configurable). An `M64`/`M65` is sent only for a port below the output count in `[AUX IO:]`; while that is unknown the press is refused, because a wrong port would close the command path (F1). |
| N1 | Alternative taken: poll `?` while the panel link is UP, also without control. Block Delete (`$B`) still needs control. |
| Manual Rapid | Jog feed = axis maximum × rapid selector (25/50/100 %); position 4 keeps the last valid value |
| Auto control, Reset long press, settings placement | Defaults: no, no, General tab |
| `reference/` | Deleted at the owner's request; restore commands in BASELINE.md |

**Answers of 2026-12-07** (to the questions of the progress report):

| Item | Answer and what follows |
|---|---|
| Selector code tables | The owner tests them on the panel; asked for a test chart. Written: TEST_PLAN.md section 2, generated from `PanelMCU/App/config.c`. Position 1 of every selector is all contacts open, the same as a broken common wire: the chart checks the common separately. |
| Coolant follows switch changes only | Accepted (MODES.md 5.3 unchanged). |
| Toggles need `[SIGNALS:]` from `$I` (read when the pendant takes control) | Accepted (MODES.md 5.2 unchanged). |
| Cable length | 3-4 m. 115200 baud stays. Advice for LIMITATIONS/BUILD_FLASH: twisted pair for the data line with its GND, shield grounded at one end, away from VFD and motor cables. A corrupted frame fails its CRC and too many lost frames make the link LOST, which stops panel motion: noise gives a lost link, never a wrong command. TEST_PLAN (M7) checks the error and loss counters with the spindle running. |
| `$I`/`$$` output | Owner asked whether the aux outputs can simply be switched as the logic says. Yes: the panel sends `M64`/`M65 P<port>` itself and the pendant reads `[AUX IO:]` from `$I` on its own when it takes control (the owner sends nothing). Only the port numbers Lube and Declamp are wired to are needed: Settings, defaults 0 and 1. The port check stays (F1). |
| Controller settings | Owner sets `$10=511` and `$22=3`. `$10=511` = report bits 0-8: machine position, buffer state, line numbers, feed/speed, pin state (`Pn:`), work offset, overrides (`Ov:`), probe coordinates, sync on offset change (grblHAL `settings.h` report mask). `$22=3` = homing enabled + single-axis homing commands (`$HX` etc.), homing at start-up not required (homing flags in `settings.h`). Both fit MODES.md: `Pn:` and `Ov:` are reported, ZRN and Home can home one axis. |
| Q7: where the docs live | **Inside the SmartPendant repo**: `SmartPendant/docs/` on branch `feature/mcp-panel` (moved 2026-12-07, contents unchanged). PanelMCU refers to `../SmartPendant/docs/`. |
| Q8: Tool Declamp safety | The spindle has a built-in encoder connected to the spindle drive, which holds the commanded speed; the owner counts that as the hardware side. Wanted: the software check confirms spindle speed 0. **Done:** when grblHAL reports a measured speed (third value of `FS:`), a measured 0 confirms the stop and there is no fixed wait. **Limit found** (grblHAL `report.c:1376`): grblHAL reports a measured speed only with spindle feedback in the controller (`spindle->get_data`: encoder input on the controller, or a VFD spindle plugin that reads the speed back). An encoder wired to the drive alone isn't seen by grblHAL; then the reported speed is the commanded one, 0 at once after M5 while the spindle still runs down. In that case the spin-down wait (`PANEL_DECLAMP_DELAY_MS`, default 5000 ms, a setting in M7, 0 switches it off) stays as the fallback. A speed-regulating drive doesn't keep the spindle from **starting** while the drawbar is released: LIMITATIONS records that the panel's check is not a safety interlock. |
| Still open | The five permissions. Which spindle feedback grblHAL has (TEST_PLAN M7: `FS:` with three values or two). |

**F16 corrected.** The STM32 ROM bootloader is in system memory and doesn't depend on the application. With the panel cable unplugged and USB-C connected to a PC, the pendant can still be updated over USB DFU (BOOT0 or `Bootloader()`), as long as the board still routes PA11/PA12 to the USB-C connector. TEST_PLAN checks it on the bench.

**New in M2: the panel BlackPill has too few free pins.** See [PINMAP.md](PINMAP.md) section 2.1. The panel needs 30 inputs and a UART TX. With SWD, its own USB, the LED and both crystals kept free, the board has only 27 usable pins. D1 ("enough GPIO") is not right as written.

---

## 1. Results in short

These findings change the plan in [AGENT_PROMPT.md](../../AGENT_PROMPT.md). Details are in section 5.

1. **One refused command blocks every later panel command until Reset (F1).**
   - After any `error:N`, GrblComm drops all line commands without sending them (`Application/GrblComm.cpp:265-273`).
   - The path reopens only after `Stop()`, `Reset()` or `Unlock()` (`Application/GrblComm.h:853, 858, 923`). This is deliberate: "Controller errors(error:N) are rejections the operator must acknowledge" (`GrblComm.cpp:1573-1574`).
   - Jogging past a soft limit returns error:15 unless the controller has `$40=1` (grblHAL `motion_control.c:812-815`).
   - **Plan:** the panel checks preconditions before it sends, shows "Controller error N — press Reset", and its Reset button reopens the path. Recommend `$40=1` in LIMITATIONS (a recommendation only).
2. **Status is polled only while the pendant is in control (F2)** (`GrblComm.cpp:154-173`).
   - Override, toggle and coolant sync are closed loops, so without control they would run on stale values.
   - Default: they run only when the pendant is in control and the state is known. **Owner decision N1.**
3. **Correction to §6.11: Lube Inch can't work in JOG state (F17).**
   - grblHAL refuses every G-code line while jogging, M64 included, with error:9 (grblHAL `protocol.c:262-263, 336-337`). That error would also close the command path (F1).
   - Lube Inch is IDLE-only.
4. **GrblComm keeps one command in flight and has no response timeout (F13, F18).**
   - Each `$J` segment waits for the previous `ok`.
   - A lost `ok` stops the jog stream, which is the safe direction, until Reset.
   - The jog design in M6 follows from this.
5. **Neither feed nor rapid override scales `$J` jogs (F20).**
   - grblHAL marks jog blocks `no_feed_override`, and they are not rapid motions (`motion_control.c:806-809`, `planner.c:314-324`).
   - This confirms §6.8. It also means the feed override selector doesn't change panel jog speed.
6. **grblHAL core never switches aux outputs off by itself (F19).**
   - M64/M65 write the output only when the line executes (grblHAL `gcode.c:4288`). Nothing in the core resets outputs on soft reset; a driver might, which is board-specific.
   - M65 is a G-code line and can be refused: not in control, command path closed, or ALARM/JOG state.
   - So the panel can't guarantee "output off on release". **Tool Declamp needs a machine-side interlock.** Owner question N6.
7. **USB removal frees about 3.4 KB of static RAM and about 13 KB of flash** (measured, section 7). That is more than the panel needs.
   - One `.ioc` can't describe both the panel build and the USB build that must still compile with the flag off (F21).
   - Proposal: the `.ioc` describes the panel build. The USB build is kept with `#if` guards in generated files, outside USER CODE (5 `.c` and 2 `.h` files, listed in section 6). **Owner decision N8.**
   - **Decided 2026-12-04 (section 0):** USB is removed and there is one build. No `#if` guards.
8. **Other corrections to the prompt:**
   - A physical single-block switch shows only in `[SIGNALS:]`, not in `NEWOPT` (F8).
   - Toggle bytes must never be sent when the controller has the physical switch (F9).
   - The BoosterPack jog commands are in `canvas/dro.c`, not `keypad.c` (F15).

Nothing found makes any of the owner's decisions D1-D8 impossible.

---

## 2. Architecture (existing)

### 2.1 Tasks

FreeRTOS stack sizes are in 32-bit words: DevCore passes the value straight to `xTaskCreate` (`DevCore/FreeRtosWrapper/Rtos.cpp:39`). Configuration: `configMAX_PRIORITIES` 7, minimal stack 128 words, heap 64,760 B (`Inc/FreeRTOSConfig.h:66-68`).

| Task | Priority | Stack | Period | Role |
|---|---|---|---|---|
| InputDrv | IDLE+2 (`Application/DevCfgUsr.h:37`) | 128 words = 512 B (`:38`) | 1 ms (`InputDrv.cpp:180`) | Scans 7 buttons and the handwheel. Calls only the most recently registered handler: a new handler becomes the list head (`InputDrv.cpp:254-263, 350-359`) and only the head is called (`:120, :172`). |
| GrblComm | IDLE+3 (`DevCfgUsr.h:40`) | 512 words = 2 KB (`:41`) | 1 ms (`GrblComm.h:1074`) | Sole owner of the controller UART. Queue of 32 messages, each an ID plus a 128-byte command (`GrblComm.h:1257-1261, 1422-1424`). |
| Application | IDLE+3 (`DevCfgUsr.h:43`) | 1536 words = 6 KB (`:44`) | 20 ms (`Application.h:206`) | Screens, soft buttons, scripts, SD card. Can block for a long time: "tasks can block for a long time(scripts, SD card)" (`DevCfgUsr.h:89-90`). |
| DevCore drivers (display, touch, sound, watchdog) | | | | Not touched by this work. |

### 2.2 Path to the controller

- **Transport.** `StHalUart uart(huart1)` (`Application/AppMain.cpp:78`) and `FramedUart framed_uart(uart)` (`:94`). The transport is chosen from NVM at start (`:149-168`); `UsbCdcUart::Create()` runs only for the USB transport (`:160-164`).
- **Queue.** Callers post into GrblComm's queue with `SendCmd`, `SendRealTimeCmd` or the inline wrappers. `ProcessMessage()` sends them in order from GrblComm's task (`GrblComm.cpp:182-309`):
  - **Realtime bytes** (ID 0) go out whenever the UART is free, in control or not (`:191-221`).
  - **Line commands** (ID ≠ 0) go out only when all three hold (`:222-273`): in control, no response pending, and the previous result OK.
  - A command that can't go now is put back at the **front** of the queue and retried 1 ms later, but only if in control (`:282-291`). Otherwise it is dropped (`:292-300`).
- **Polling.** `?` is sent every 100 ms, only while in control (`GrblComm.cpp:154-173`). After 300 ms without a status report the state becomes UNKNOWN (`:98-105`).
- **In control.** `IsInControl()` is `grbl_mpgMode || GetFullControlMode()` (`GrblComm.h:374`).
  - `grbl_mpgMode` follows the report's `MPG:` field (`GrblComm.cpp:2178-2187`).
  - Control is taken and released with `GainControl()` (`GrblComm.cpp:314-359`, which also requests a full report at `:358`) and `ReleaseControl()` (`:364-415`).
  - `NVM::AUTO_MPG_ON_START` calls `GainControl()` at start (`Application.cpp:156-159`). The USR button toggles control (`Application.cpp:534-538`).

### 2.3 UI paths that the panel touches

- **Left soft button** (`Application::ProcessCallback`, `Application.cpp:284-351`): goes to the current screen first. If the screen returns `ERR_UNHANDLED_REQUEST`, the fallback is `Run()` when the state isn't RUN, otherwise `Hold()` (`:312-323`).
- **Right soft button:** Unlock, Reset or Stop, depending on state (`:324-345`).
- **Physical left and right buttons** press the soft buttons (`Application.cpp:514-529`).
- **Screens:** `scr[16]`, `scr_cnt` and `scr_idx` are private, with no accessor (`Application.h:216-220`).
- **Settings:** 4 tabs (`SettingsScr.cpp:51-59`). `MAX_TABS = 4` (`Tabs.h:37`), and `Tabs.cpp:52` clamps to it.

### 2.4 Planned additions

This follows AGENT_PROMPT §5.2, adjusted by the findings in section 5:

```
USART6 on PA11 (TX) / PA12 (RX), RX on DMA2 Stream1 ch5 circular (TX on Stream6 ch5, optional)
  └─ PanelLink task: new AppTask with its own stack, 10 ms tick, priority decided in M4
       ├─ frame parser, CRC, SEQ, timeout → snapshot, press counters, link UP/LOST
       └─ PanelCtrl::Step() every 10 ms: pure logic, host-tested against a GrblComm stub
             ├─ GrblComm: realtime bytes, SendCmd, getters
             │    (small additions only: rapid override getter/setter, H:, Pn: flags, $22 bit 1, OS/BD/SIGNALS)
             └─ Application: UI-only actions posted with AppTask::Callback
                  (Cycle Start through ProgramSender, panel status strip)
```

PanelCtrl runs in PanelLink's task, not Application's. Feed Hold, jog cancel and link-loss handling must not wait behind a script or an SD write (F6).

---

## 3. Reused APIs

### 3.1 GrblComm

`Application/GrblComm.h` unless noted.

| API | Where | What matters for the panel |
|---|---|---|
| Realtime constants | `:93-147` | `CMD_RESET` 0x18 `:103`, `CMD_CYCLE_START` 0x81 `:115`, `CMD_FEED_HOLD` 0x82 `:116`, `CMD_JOG_CANCEL` 0x85 `:119`, `CMD_STATUS_REPORT_ALL` 0x87 `:121`, `CMD_OPTIONAL_STOP_TOGGLE` 0x88 and `CMD_SINGLE_BLOCK_TOGGLE` 0x89 `:122-123`, `CMD_MPG_MODE_TOGGLE` 0x8B `:125`, feed override 0x90-0x94 `:127-131`, rapid 0x95-0x97 `:132-134`, spindle 0x99-0x9E `:136-141`, flood toggle 0xA0 `:142` |
| `SendRealTimeCmd(cmd, priority = true)` | `:824` | Any single byte; sent whether or not in control |
| `SendCmd(cmd, id)` | `:816`; `GrblComm.cpp:683-721` | Refused unless in control and state ≠ UNKNOWN (`GrblComm.cpp:688`). Then subject to the gates in 2.2. |
| `GetCmdResult(id)` | `:806`; `GrblComm.cpp:603-623` | `Status_Cmd_Not_Executed_Yet` while pending, then the result. `Status_Next_Cmd_Executed` once a later command was sent. |
| `IsRespondPending()` | `:801` | One command in flight (F13) |
| `Run()`, `Hold()` | `:839`, `:844` | 0x81 and 0x82, realtime |
| `Stop()`, `Reset()` | `:853`, `:858` | Also set the result back to OK and abandon pending IDs, which reopens the command path (F1) |
| `Unlock()` | `:923` | `$X`; also reopens the path |
| `Homing()` | `:943` | `$H`, all axes. The panel sends `$H<letter>` with `SendCmd` and never falls back to `$H` (§6.6). |
| `FeedReset`, `FeedCoarsePlus/Minus`, `FeedFinePlus/Minus` | `:863-883` | Realtime |
| `SpeedReset`, `SpeedCoarse*`, `SpeedFine*` | `:888-908` | Realtime |
| `CoolantFloodToggle()` | `:913` | Realtime 0xA0 |
| `Jog(axis, distance, feed_x100, is_absolute)` | `:968`; `GrblComm.cpp:769-807` | IDLE or JOG only (`:776`). Clamps feed to `$110+axis` (`:784-785`). Sends `$J=<G20/G21><G90/G91><axis><distance>F<feed>` (`:794`). The distance is an integer in units of 0.001 mm, 0.0001 in or 0.001° (`GrblComm.cpp:44`, `GrblComm.h:474`). |
| `JogInMachineCoodinates(axis, distance, feed_x100)` | `:973`; `GrblComm.cpp:812-847` | `$J=%sG53G90%s%sF%s` (`:834`). **No feed clamp** (F7). |
| `GainControl()`, `ReleaseControl()`, `GetFullControlMode()`, `IsInControl()`, `GetMpgMode()` | `:359`, `:364`, `:369`, `:374`, `:379` | See 2.2 |
| `GetState()` | `:409` | `state_t` (`:60-74`). There is no E-stop state: grblHAL reports E-stop as `Alarm` (grblHAL `report.c:1293-1299`). |
| `GetStatusCode()` | `:434` | Last command result; the error number for F1 |
| `GetNumberOfAxis()`, `IsRotaryAxis()` | `:389`, `:404` | From `[AXS:]` (`GrblComm.cpp:2240-2268`) |
| `GetAxisMachinePosition()`, `GetAxisPosition()` | `:610`, `:615` | |
| `IsMetric()`, `GetReportUnitsScaler(axis)` | `:459`, `:474` | Units for jog and MPG steps |
| `IsHomingEnabled()` | `:605` | `$22` bit 0. The whole `$22` value is stored (`GrblComm.cpp:1682-1688`), so bit 1 needs only a getter. |
| `GetAxisMaxFeedX100(axis)` | `:652`; `GrblComm.cpp:584-598` | From `$110`-`$115` (`GrblComm.cpp:1691-1701`) |
| `GetFeedOverride()`, `GetSpeedOverride()` | `:735`, `:740` | From `Ov:` (`GrblComm.cpp:1876-1902`) |
| `GetCoolantFlood()`, `IsSpindleRunning()` | `:745`, `:765` | From `A:` (`GrblComm.cpp:2142-2171`) |
| `GetSpindleActualSpeed()` | `:780` | 0 when the report carries no actual RPM (`GrblComm.cpp:1934`) |
| `GetPinsStr()` | `:414` | First 9 letters of `Pn:` only (F3) |

Missing pieces, all small additions:
- `GetRapidOverride()`: the value is already parsed into the private `grbl_rapid_override` (`:1178`).
- `SetRapidOverride(pct)`: an inline that maps 100/50/25 to 0x95/0x96/0x97.
- `|H:` parsing plus `IsAxisHomed(axis)` (F4).
- A flags byte for the `Pn:` letters (F3).
- A getter for `$22` bit 1.
- Capability flags from `NEWOPT` `OS`/`BD` and `[SIGNALS:]` (F8).

### 3.2 Application, ProgramSender, DirectControlScr, InputDrv, NVM, Settings

| API | Where | Use |
|---|---|---|
| `Application::ProcessCallback` left-button path | `Application.cpp:312-323` | Cycle Start routing (F5) |
| `ProgramSender::ProcessCallback(&left_btn)` | `ProgramSender.cpp:1237-1296` | The only way to start a program; there is no public start method. Starts when all of these hold (`:1250`): not running, in control, IDLE, lines > 0, `select == 0`, text or file present, `Status_OK`. Otherwise it returns `ERR_UNHANDLED_REQUEST`. Right button at `:1298-1304`. |
| `DirectControlScr::TimerExpired` | `DirectControlScr.cpp:262-403` | Reference MPG algorithm:<br>• distance allowance from max feed (`:269-296`)<br>• pending clicks capped, the rest dropped (`:329-334, 386-403`)<br>• lathe X inverted (`:341-347`)<br>• feed from wheel speed: minimum 20 clicks/s, 600 mm/min (21600 deg/min) on a direction change (`:349-375`)<br>• `Jog()` (`:378`)<br>Encoder callback at `:641-664`. |
| `InputDrv` buttons, handlers, `GetEncoderSpeed` | `InputDrv.h:39-48, 118-128, 164` | Not used by the panel (it has its own link). The local buttons keep working unchanged. |
| NVM IDs | `NVM.h:47-79` | General 1-8 (`TX_CONTROL`=1 … `SCREEN_INVERT`=8), MPG 32-44, probe 64-70. IDs have been explicit since commit `f995d12` and none was ever removed, so **9-31 have never been used**. `Transport` enum at `NVM.h:88-93` (USB = 2). `PARAMS_CNT` at `:162`. |
| Settings rows | `SettingsScr.cpp:164-186, 246-249, 325-328, 372-375`; `GetMenuString` `:543` | Rows map to IDs by tab offset, so new IDs must be consecutive inside one tab (CLAUDE.md invariant) |

---

## 4. Re-verification of AGENT_PROMPT §3

| # | Claim in §3 | Result | Evidence |
|---|---|---|---|
| 1 | STM32F411CEU, FreeRTOS, C++; RAM full, 16 B spare | **Confirmed, with different numbers** | With the CI toolchain, 24 B are free in Release and 48 B in Debug, above the 512 B stack reserve ([BASELINE.md](BASELINE.md)). The heap is 64,760 B (`Inc/FreeRTOSConfig.h:68`). CLAUDE.md:307 says 16 B and 64,792 B. |
| 2 | `huart1` = USART1, PA9/PA10, DMA2 Stream5 ch4 RX / Stream7 ch4 TX | Confirmed | `Src/usart.c:87-88, 105-106`; `SmartPendant.ioc` PA9/PA10 |
| 3 | Other DMA: Stream2 ch2 SPI1 TX, Stream3 ch4 SDIO | Confirmed | `Src/spi.c:98-99`, `Src/sdio.c:97-98`; IRQs `Src/dma.c:46-57` |
| 3a | USART6: RX Stream1 ch5, TX Stream6 ch5 | **Consistent, not machine-checked** | RM0383 Table 28 puts USART6_RX on DMA2 Stream1 and Stream2, and USART6_TX on Stream6 and Stream7, all channel 5. Stream2 and Stream7 are taken, so Stream1 and Stream6 are the only choice. The HAL has no request table to check against (`DMA_CHANNEL_5` exists, `stm32f4xx_hal_dma.h:206`). CubeMX validates it in M4. |
| 4 | PA11/PA12 are USB_OTG_FS in the `.ioc`; `MX_USB_DEVICE_Init()` sits outside USER CODE in `StartDefaultTask`; `UsbCdcUart_RegisterInterface()` sits inside USER CODE; `GPIO_AF8_USART6` exists | Confirmed | `.ioc:193-198`; `Src/freertos.c:170` (USER CODE blocks end at `:166` and start again at `:171`); `Src/usb_device.c:91-94`; `stm32f4xx_hal_gpio_ex.h:118` |
| 5 | `Src/` and `Inc/` are CubeMX-generated | Confirmed | USER CODE markers throughout. Section 6 lists every edit needed outside them. |
| 6 | GrblComm: singleton task, 1 ms tick, takes `IUart&` | Confirmed | `GrblComm.h:1074, 1422-1424` |
| 7 | Public API list | Confirmed; all exist | Section 3.1. `JogInMachineCoodinates` builds `$J=<G20/G21>G53G90<axis><dist>F<feed>` (`GrblComm.cpp:834`). |
| 8 | G-code and `$J` only when in control; jog only in IDLE/JOG; realtime regardless | **Confirmed, incomplete** | `GrblComm.cpp:191-221, 222, 292-300, 688, 776`. Line commands also need the previous result to be OK (F1), and only one is in flight at a time (F13). |
| 9 | `grbl_rapid_override` parsed, no getter or setter | Confirmed | `GrblComm.h:1178`; `GrblComm.cpp:1876-1902` |
| 10 | `\|H:` not parsed | Confirmed | `ParseData` has no `H:` branch (`GrblComm.cpp:2044-2210`) |
| 11 | `Pn:` omitted when nothing is active: does the pendant clear the string? | **Yes, it clears it**, but keeps only 9 letters | `pins = false` at the start of each report (`GrblComm.cpp:2049`); the string is cleared when no `Pn:` arrives (`:2196`). `grbl_pins[10]` (`GrblComm.h:1200`, copy loop `GrblComm.cpp:2119-2133`). See F3. |
| 12 | InputDrv: 7 buttons plus handwheel; most recently registered handler wins | Confirmed | `InputDrv.h:39-48`; `InputDrv.cpp:120, 172, 254-263, 350-359` |
| 13 | Soft buttons: left Run/Hold, right Stop/Reset/Unlock | **Confirmed, with a detail** | The left button goes to the current screen first (`Application.cpp:312-323`). See F5. |
| 14 | `GainControl()`/`ReleaseControl()`, `AUTO_MPG_ON_START` | Confirmed | `GrblComm.cpp:314-415`; `Application.cpp:156-159` |
| 15 | Host tests: `python3 Tests/host/run.py` | Confirmed | Baseline passes ([BASELINE.md](BASELINE.md)) |
| 16 | 0x88/0x89 work only without a physical switch; `$B`/`$O` likewise; `$I` shows `OS,`/`BD,` | **Confirmed, with two corrections** | grblHAL `protocol.c:930-938`; `system.c:372-394`; `report.c:1058-1062`.<br>• With a physical switch the byte is **not dropped**: it is passed on as input (F9).<br>• `$B`/`$O` return error:3 then, which closes the command path (F1).<br>• A physical single-block switch has no `NEWOPT` flag; it shows only as `Q` in `[SIGNALS:]` (F8). |
| 17 | `Pn:` letters: L block delete, T optional stop, Q single block, E E-stop, H feed hold, R reset | **Confirmed, with a detail** | grblHAL `report.c:164-166`. With a physical switch `Pn:` shows the switch, otherwise the software flag (`report.c:1422-1429`), so the letter is always the effective state. Needs `$10` bit 4 (pin state) (`report.c:1408`, `settings.h:664`). |
| 18 | Single-axis homing needs `$22` bit 1 | Confirmed | grblHAL `system.c:481-494`; `settings.h:719-729` |
| 19 | Homed state in `\|H:<all_homed>,<mask>` | **Confirmed, with limits** | grblHAL `report.c:1581-1586`. The mask is present only when `$22` bit 1 is set. The field is sent only on change or in a full report. See F4. |
| 20 | Override limits and steps; rapid 100/50/25; no absolute set | Confirmed | grblHAL `grbl.h:200-223`; `protocol.c:649-685` |
| 21 | `M62`-`M65` need free digital outputs; `M64`/`M65` are immediate | **Confirmed, incomplete** | grblHAL `gcode.c:1958-1966` (error:20 without free outputs), `:2605-2624` (P range, error:39), `:4280-4288` (immediate). They are also refused in JOG, ALARM and ESTOP states (F17). |
| 22 | Axis letters XYZABC contiguous; B needs ≥ 5 axes | **PENDING** `$I` | `[AXS:<n>:<letters>]` (grblHAL `report.c:1020-1030`), parsed at `GrblComm.cpp:2240-2268` |
| 23 | BoosterPack: jog on key down, 0x85 on key up, in `keypad.c` | **Corrected** | `keypad.c` only tracks key state (`:187, 432-439`). The commands are sent from `canvas/dro.c`: jog on key down (`:643-646`), `CMD_JOG_CANCEL` on release (`:863-865`). See F15. |

---

## 5. Findings

Each finding gives the fact with evidence, the consequence, and the plan.

**F1 — A refused command closes the command path until Reset.**
- Fact:
  - `error:N` stores N as the result (`GrblComm.cpp:2278-2285`).
  - While the result isn't OK, every line command is dropped without being sent (`:265-273`).
  - Only `Stop()`, `Reset()` and `Unlock()` set it back (`GrblComm.h:853, 858, 923`); a transport failure recovers by itself (`GrblComm.cpp:1568-1580`).
- Panel commands that can be refused:
  - `$J` past a soft limit: error:15 when `$40=0` (grblHAL `motion_control.c:812-815`).
  - Any G-code line in JOG, ALARM or ESTOP state: error:9 (`protocol.c:262-263, 336-337`).
  - `$B` with a physical switch: error:3 (`system.c:372-382`).
  - `$H<axis>` when grblHAL refuses it (`system.c:481-494`).
- Consequence: one refused panel command silently disables all later panel line commands (jog, MPG, ZRN, Home, M64/M65, `$B`), and the touchscreen's too, until Reset.
- Plan:
  - PanelCtrl checks preconditions before sending, so refusals are rare.
  - While `GetStatusCode()` is an error, it sends only realtime bytes and shows "Controller error N — press Reset".
  - The panel Reset button calls `Reset()`, which reopens the path. No GrblComm change.
  - LIMITATIONS recommends `$40=1` ("Limit jog commands to machine workspace for homed axes", grblHAL `settings.c:2602`). This is a recommendation, never applied.

**F2 — Status is polled only while in control.**
- Fact:
  - `?` is sent only when `IsInControl()` (`GrblComm.cpp:154-173`).
  - Without control the pendant gets only what the controller sends by itself, and after 300 ms the state is UNKNOWN (`:98-105`).
  - Realtime bytes still work: the controller queues every realtime byte from the MPG port even when that port isn't the active stream (grblHAL `stream.c:695`).
- Consequence: without control, `GetFeedOverride()`, `GetCoolantFlood()` and the `Pn:` letters are stale. A closed loop on stale data would keep toggling.
- Plan (safe default):
  - Overrides, toggle sync and coolant sync run only when in control and the state isn't UNKNOWN.
  - Reset, Feed Hold and Cycle Start always work.
  - **Owner decision N1:** alternatively, poll `?` while the panel link is UP even without control. That is a small GrblComm change; the controller answers `?` on the MPG port only if that port can transmit (grblHAL `stream.c:686-692`).

**F3 — `Pn:` is cut to 9 letters.**
- Fact: `grbl_pins[10]` (`GrblComm.h:1200`, copy loop `GrblComm.cpp:2119-2133`). grblHAL prints limit letters first, then control letters (grblHAL `report.c:1430-1467`).
- Consequence: with several inputs active, E, L, T or Q can be lost.
- Plan: while copying, also set a flags byte from the whole field (E, L, T, Q, H, P) and add a getter. The existing string is unchanged.

**F4 — `H:` arrives only on change or in a full report.**
- Fact: `|H:<0|1>[,mask]`; the mask only with `$22` bit 1 (grblHAL `report.c:1581-1586`). GrblComm doesn't parse it.
- Consequence: after the pendant starts or takes control, the homed state is unknown until a change or a full report.
- Plan:
  - Parse `H:` into known / all-homed / mask.
  - `GainControl()` already requests a full report (`GrblComm.cpp:358`). PanelCtrl also sends 0x87 when ZRN mode is entered with the state unknown.
  - ZRN refuses while the state is unknown ("Axis not referenced"), which is safe.
  - Without a mask (`$22` bit 1 off), ZRN uses the all-homed flag.

**F5 — Cycle Start can't simply press the left soft button.**
- Fact: ProgramSender starts only from its left-button handler (`ProgramSender.cpp:1237-1296`, conditions `:1250`). In RUN, Application's fallback for the left button is `Hold()` (`Application.cpp:312-323`). The current screen index is private (`Application.h:216-220`).
- Plan (**DEFAULT — CONFIRM, N2**):

  | State | Cycle Start does |
  |---|---|
  | HOLD or TOOL | `Run()` (realtime, works without control) |
  | IDLE, ProgramSender is the current screen | Post a callback into the Application task that runs ProgramSender's left-button handler, which is its own start path |
  | IDLE, any other screen | `Run()`, the same as the left button's fallback |
  | RUN | `Run()`, harmless; never `Hold()` |

  This needs a small current-screen accessor in Application.

**F6 — The Application task is slow and can block.**
- Fact: 20 ms period (`Application.h:206`). Scripts and SD writes can block it (`DevCfgUsr.h:89-90`).
- Plan: PanelCtrl runs in PanelLink's own task. Only UI actions (F5, display) are posted to Application.

**F7 — `JogInMachineCoodinates` doesn't clamp the feed.**
- Fact: `GrblComm.cpp:812-847`, unlike `Jog()` at `:784-785`.
- Plan: PanelCtrl clamps `PANEL_ZRN_FEED` with `GetAxisMaxFeedX100()`. No GrblComm change.

**F8 — How to tell that the controller has a physical switch.**
- Fact: `NEWOPT` has `OS` and `BD` (grblHAL `report.c:1058-1062`) but no single-block flag. `[SIGNALS:...]` lists every physical control input with the same letters as `Pn:` (`report.c:1115-1118`), so `L`, `T` and `Q` appear there. GrblComm parses `NEWOPT` only for ATC (`GrblComm.cpp:2234-2239`) and doesn't parse `[SIGNALS:]`.
- Plan: parse `[SIGNALS:]` for `L`, `T`, `Q` into capability flags (a small GrblComm addition). For each switch the controller owns, PanelCtrl sends no toggle and shows "<name>: controller switch".

**F9 — Never send 0x88 or 0x89 when the controller has the switch.**
- Fact: `drop = !hal.signals_cap.<signal>` (grblHAL `protocol.c:930-938`). With a physical switch the byte isn't consumed as a realtime command; it is passed on as input.
- Plan: as F8.

**F10 — Where the panel settings go.**
- Fact: all 4 tabs are used and `MAX_TABS = 4` (`Tabs.h:37`, `SettingsScr.cpp:51-59`). IDs 9-31 have never been used.
- Plan (**DEFAULT — CONFIRM, N3**):
  - The 8 panel settings take IDs 9-16, consecutive after `SCREEN_INVERT` (8), as rows at the end of the General tab. That keeps the row-to-ID ordering rule.
  - The rows and IDs exist only with `PANEL_LINK_ENABLED`.
  - Alternative: a fifth tab "PANEL". That costs RAM, and the tab labels would get narrower.

**F11 — No alarm-code getter.**
- Fact: `grbl_alarm` is private (`GrblComm.h:1198`), and the substate isn't kept.
- Plan: Home mode sends `$H<axis>` in IDLE or ALARM and lets grblHAL's own checks decide (grblHAL `system.c:481-494`). A refusal goes through F1.

**F12 — The override loop makes one step per status report.**
- Fact: grblHAL adds `Ov:` to the next report after any override change (grblHAL `planner.c:786`, `spindle_control.c:714`); otherwise it refreshes `Ov:` every 10 reports when idle and every 20 when busy (`report.c:1470-1488`).
- Consequence: about 100 ms per step while in control. 10 % to 160 % takes 15 coarse steps, about 1.5 s.
- Plan: send one step, then wait for a new `Ov:` before the next. If no new value arrives within 1 s, stop and show a message.

**F13 — One command in flight.**
- Fact: a line command waits for the previous response (`GrblComm.cpp:222`) and is put back at the front of the queue meanwhile (`:282-291`). grblHAL sends `ok` for `$J` once the block is in the planner, not when the motion ends.
- Plan (M6):
  - Send a new segment only after the previous `ok`.
  - Allow at most 2 accepted segments that haven't run yet, estimated from their length and feed.
  - Segment length is feed × 60 ms by default, configurable within the 50-100 ms of §6.3.
  - If the 0x85 after release is lost, the overrun is at most 2 segments.

**F14 — `A:` is printed only on change.**
- Fact: grblHAL prints `A:` only when spindle or coolant state changes, as an empty `A:` when everything went off (grblHAL `report.c:1534-1562`). GrblComm clears the flags when `A:` is present and keeps them when it is absent (`GrblComm.cpp:2142-2171`).
- Consequence: the coolant state is right unless a change report was lost. The full report at `GainControl()` resyncs it.
- Plan: coolant sync is rate-limited (≥ 300 ms) and re-checked after the next report. After 3 toggles with no matching `A:` change it stops and shows "Coolant: no feedback".

**F15 — BoosterPack citation (correction).** See row 23 of section 4. The pattern is unchanged (jog on press, 0x85 on release), and no code is copied.

**F16 — SmartPendant's PA11/PA12 are the panel UART after D2.**
- Consequences:
  - The pendant's USB-C data lines become the panel link, so the connector must not be connected to a computer for data. Power-only use depends on the board and is a TEST_PLAN item.
  - The STM32 ROM bootloader (entered with BOOT0 or SmartPendant's `Bootloader()`, `AppMain.cpp:277`) also listens for USB DFU on PA11/PA12. Whether the panel's traffic on PA12 disturbs a USART1 update has not been checked.
  - **Corrected 2026-12-04:** the ROM bootloader doesn't depend on the application, so USB DFU still works with the panel cable unplugged, if USB-C is still wired to PA11/PA12 (section 0).
- Plan:
  - BUILD_FLASH documents SWD and the USART1 bootloader.
  - It advises unplugging the panel cable before a bootloader update.
  - TEST_PLAN checks it on the bench.
  - The panel BlackPill keeps its own PA11/PA12 free for its own DFU (§5.1).

**F17 — Lube Inch only in IDLE (correction to §6.11).**
- Fact: grblHAL refuses G-code lines in JOG, ALARM and ESTOP states with error:9 (grblHAL `protocol.c:262-263, 336-337`). M64/M65 are G-code lines. For `$J` lines the check is JOG only (`:262`).
- Plan:
  - Lube Inch is allowed in IDLE only.
  - Tool Declamp is already IDLE-only (§6.11).
  - If a jog is running when Lube is pressed, the press is refused with a message. Lube is not queued.

**F18 — No response timeout for a command in flight.**
- Fact: a pending response is cleared only by:
  - `ok` (`GrblComm.cpp:2021-2031`), `error:` (`:2278-2285`), or a NAK from the framed transport (`:2332-2339`);
  - loss of control or an UNKNOWN state (`:107-121`);
  - `Stop()`, `Reset()` or `Unlock()`.
- Consequence: on the plain UART transport, a lost `ok` blocks line commands as long as status keeps arriving.
- Plan: the jog stream simply stops, which is safe. PanelCtrl shows "Controller not responding — press Reset" if a result stays pending for more than 1 s. No GrblComm change.

**F19 — Aux outputs: no automatic off, no feedback.**
- Fact:
  - The only writers are M64/M65 at execution (grblHAL `gcode.c:4288`) and synchronized M62/M63 (`stepper.c:287`).
  - Soft reset in the core doesn't touch outputs (`grbllib.c:460-509`); drivers can hook `grbl.on_reset` (`motion_control.c:1193-1194`).
  - Status reports don't include output states.
- Consequence: if M65 is refused or lost, the output stays ON, and the panel can't see it.
- Plan:
  - PanelCtrl remembers "output believed ON" and retries M65 until it is accepted.
  - While unconfirmed, it shows a banner, and Reset doesn't clear the banner.
  - LIMITATIONS and TEST_PLAN require the machine to stop the spindle by its own means while the drawbar is released.
  - **Owner question N6:** does the machine have that interlock?

**F20 — Overrides don't apply to jogs.**
- Fact: jog blocks are `no_feed_override` (grblHAL `motion_control.c:806-809`) and aren't rapid motions, so neither override is applied (`planner.c:314-324`).
- Consequence: the rapid selector doesn't affect jogs (as §6.8 says), and neither does the feed selector. Manual Rapid works by asking for the axis maximum rate.

**F21 — One `.ioc` can't describe two builds.**
- Fact: CubeMX regenerates `Src/` and `Inc/` from the single `SmartPendant.ioc`. The prompt asks for two things at once:
  - the `.ioc` changed to the panel configuration (§3);
  - the USB build still compiling and working with the flag off (§5.2).
- Plan and rejected alternative: section 6. **Owner decision N8.**

---

## 6. USB removal: impact list

### 6.1 One `.ioc`, two builds (F21)

**Superseded 2026-12-04 (section 0): USB is removed, one build.** The `.ioc` describes the panel build. M4 edits the generated files as CubeMX would generate them, with no `#if` guards, so a regeneration keeps the panel build. The table in 6.2 still lists the places; "panel build only" now means "always". The proposal below is kept for the record.

**Proposal (DEFAULT — CONFIRM, N8).**
- The `.ioc` describes the **panel** build: USART6 on PA11/PA12 with DMA, no USB. A future CubeMX regeneration then produces a working panel build.
- M4 writes the generated files the way CubeMX would generate them from that `.ioc`.
- The USB build (flag off) keeps working through `#if defined(PANEL_LINK_ENABLED)` guards around the parts that differ. These guards are outside USER CODE, and a regeneration removes them. After a regeneration only the panel build is guaranteed; BUILD_FLASH says so.
- `PANEL_LINK_ENABLED` stays in `Application/DevCfgUsr.h`, as §5.2 says. That header is plain C: it includes only `stm32f4xx.h` (`DevCfgUsr.h:25`). The generated C files include it from their `USER CODE BEGIN Includes` blocks.
- No CMake change is needed. The build uses `-ffunction-sections -fdata-sections` and `--gc-sections` (`CMakeLists.txt:17, 47`). Once nothing calls the USB stack, its code and static RAM are dropped at link time. M4 measures this.

**Rejected alternative:** keep the `.ioc` as the USB build and add USART6 by hand. A regeneration would then put `MX_USB_DEVICE_Init()` back into the panel build. USB would take PA11/PA12 again with no build error, so the link would silently stop working.

### 6.2 Places touched

| # | Place | Inside USER CODE? | Change |
|---|---|---|---|
| 1 | `SmartPendant.ioc` | — | Remove USB_DEVICE and USB_OTG_FS (`:94-95`) and the CDC configuration (`:432-441`). PA11/PA12 become USART6_TX/RX (`:193-198`). Add the USART6 RX and TX DMA requests next to `:5-9`. Clocks unchanged: the 48 MHz PLLQ output (`:394-395`) also feeds SDIO. |
| 2 | `Src/freertos.c:170`: the `MX_USB_DEVICE_Init()` call | **No** (blocks end at `:166` and start at `:171`) | Not called in the panel build |
| 3 | `Src/stm32f4xx_it.c:250` `OTG_FS_IRQHandler`; `Inc/stm32f4xx_it.h` | **No** | OTG handler only in the USB build. USART6, DMA2 Stream1 and DMA2 Stream6 handlers only in the panel build. |
| 4 | `Src/usart.c`, `Inc/usart.h` | **No** | Panel build only: `huart6`, its DMA handles, `MX_USART6_UART_Init()`, and the USART6 branches of `HAL_UART_MspInit`/`MspDeInit` (PA11/PA12 AF8) |
| 5 | `Src/dma.c` | **No** | Panel build only: DMA2 Stream1 and Stream6 interrupt enables |
| 6 | `Src/main.c` | **No** (CubeMX puts the init call in its own sequence) | Panel build only: the `MX_USART6_UART_Init()` call |
| 7 | USB files: `Src/usb_device.c`, `usbd_conf.c` (`:83-87` sets PA11/PA12 to AF10), `usbd_desc.c`, `usbd_cdc_if.c`; `Inc/usb_device.h`, `usbd_*.h`; `Middlewares/ST/STM32_USB_Device_Library` | Files | Unchanged and still compiled (the `GLOB_RECURSE` in `CMakeLists.txt:7-11`). In the panel build nothing references them, so the linker drops them. Kept on disk (rule 8). |
| 8 | `Application/UsbCdcUart.cpp/.h` | Application | In the panel build its USB code is compiled out and `GetInstance()` returns `nullptr`. `SettingsScr.cpp:617` and `GrblComm.cpp` need no change. |
| 9 | `Application/AppMain.cpp:149-168` (`UsbCdcUart::Create()` at `:160-164`) | Application | In the panel build the USB transport isn't created. A stored `TRANSPORT_USB` (`NVM.h:88-93`; enum values are permanent) is treated as plain UART. |
| 10 | `Application/GrblComm.h:37` `SEND_DATA_TO_USB` | Application | Every use is already inside `#if defined(SEND_DATA_TO_USB)` (for example `GrblComm.cpp:32-35, 2406-2425`). Add an `#error` if both it and `PANEL_LINK_ENABLED` are defined. |
| 11 | `AppMain.cpp:277` `Bootloader()` (USB DFU comment at `:307`), `CalibrateHSI` (`:321`) | Application | Code unchanged. The comment and BUILD_FLASH are updated (F16). |
| 12 | Host test `Tests/host/usb_cdc_uart.cpp` with its stubs (`Tests/host/stubs_usb/`) | Tests | Unchanged. It builds `UsbCdcUart` on the PC, independent of the target flag. |
| 13 | README, CLAUDE.md | Docs | BUILD_FLASH and PINMAP describe the change. CLAUDE.md is not edited: it is the maintainer's file. |

Rows 2-6 are hand edits to generated files outside USER CODE. That is 5 `.c` and 2 `.h` files. New code goes inside USER CODE blocks where CubeMX offers one; the M4 report lists every edit that has to sit outside.

---

## 7. RAM and flash plan

### Measured from the USB stack in the Release ELF

| Symbol | Bytes |
|---|---|
| `hpcd_USB_OTG_FS` (PCD handle) | 1,252 |
| `hUsbDeviceFS` | 732 |
| `USBD_StrDesc` | 512 |
| `mem.0` (`USBD_static_malloc`, `usbd_conf.c:617-619`) | 544 |
| CDC RX and TX buffers | 64 + 64 |
| Descriptors and other | rest |
| **Total static RAM** | **about 3,373** |
| USB `.text` and `.rodata` | about 13,098 (flash) |

### Panel needs

All of this is allocated with `new(std::nothrow)` at start-up, so it sits low in the heap and doesn't fragment it. Each allocation is checked for `nullptr`; on failure the panel stays LOST and the pendant otherwise works normally.

| Item | Estimate (B) | Notes |
|---|---|---|
| `StHalUart` for USART6 | ~100 | Same class as `uart` (`AppMain.cpp:78`) |
| DMA RX ring | 128-256 | Circular; a STATUS frame is about 30 B every 20 ms |
| PanelLink task stack | 1,024 (256 words) | Measured with the stack high-water mark in M4 and adjusted |
| Task control block | ~100 | FreeRTOS |
| Snapshot, press counters, statistics | ~80 | `uint32_t` counters (CLAUDE.md invariant) |
| PanelCtrl state | ~100 | |
| **Total** | **about 1.6-1.8 KB** | |

### Plan

- The USB static RAM that's freed (about 3.4 KB) goes to `configTOTAL_HEAP_SIZE` (CLAUDE.md:307).
- Net: the largest free heap block, which limits program and script size (CLAUDE.md:194), grows by about 1.6 KB compared with today.
- With `PANEL_LINK_ENABLED` off, sizes stay at the baseline. (No longer applies: one build, section 0.)
- M4 reports the measured deltas against [BASELINE.md](BASELINE.md).

---

## 8. Feature support matrix

**Every row is PENDING `docs/controller/*`.** For each feature: what it needs, where that shows up, and what the panel does without it.

| Feature | Needs | Where it shows | Without it |
|---|---|---|---|
| Axis selector X, Y, Z | 3 axes | `$I`: `[AXS:<n>:<letters>]` | — |
| Axis selector B, C | Axes B and C exist | Same; letters, not only the count | Position shown as invalid, with "Axis not available" |
| Home mode (`$H<axis>`) | Homing on (`$22` bit 0) and single-axis commands (`$22` bit 1) | `$$`: `$22` | Refused with a message, no `$H` fallback. Recommend `$22` bit 1 in LIMITATIONS. |
| ZRN homed check per axis | `H:` mask (needs `$22` bit 1) | `?`: `\|H:` | Uses the all-homed flag; refuses if it is unknown |
| Lube Inch / Tool Declamp | 2 free digital outputs, ports 0 and 1 | `$I`: `[AUX IO:<din>,<dout>,<ain>,<aout>]` with dout ≥ 2 | Buttons disabled, with a message |
| Optional Stop toggle | No physical optional-stop input | `$I`: no `OS` in NEWOPT, no `T` in `[SIGNALS:]` | "Optional stop: controller switch" |
| Block Delete toggle | No physical block-delete input | `$I`: no `BD`, no `L` | "Block delete: controller switch" |
| Single Block mode | No physical single-block input | `$I`: no `Q` in `[SIGNALS:]` | "Single block: controller switch" |
| Toggle and E-stop feedback | `$10` bit 4 (pin state) | `$$`: `$10`; `?`: `Pn:` | Toggle sync off (it is blind otherwise); B0 is still monitored |
| Override feedback | `$10` bit 6 (overrides) | `$$`: `$10`; `?`: `Ov:` | Override loop off |
| Actual spindle RPM | `$10` bit 3 (feed and speed) and an RPM source | `?`: `FS:` | Declamp relies on spindle off (§12 item 2) |
| E-stop | E-stop input | `$I`: `ES` in NEWOPT; `?`: `Pn:E`, state `Alarm` | Panel B0 only |
| Pendant control | MPG mode | `$I`: `MPG` in NEWOPT; `?`: `MPG:` | Only full-control transport |
| Manual Rapid and feed clamp | `$110`-`$115` | `$$` | Jog feed not clamped by the panel; GrblComm's clamp is skipped when unknown (`GrblComm.cpp:785`) |
| Jog past a soft limit | `$40=1` recommended | `$$`: `$40` | error:15 closes the command path (F1) |
| Units of jog and MPG steps | `$13` | `$$` | Default metric |
| Coolant flood | Flood output | `?`: `A:` with `F` | Coolant switch ignored |
| Rapid override 25/50/100 | Always available | `?`: third value of `Ov:` | — |

How to capture the outputs: [controller/README.md](controller/README.md).

---

## 9. Items for owner decision

### From AGENT_PROMPT §12

Defaults are used until the owner answers.

| # | Item | Default implemented |
|---|---|---|
| 1 | Lube Inch / Tool Declamp: momentary or pulse | Momentary |
| 2 | "Spindle at 0 RPM" | Spindle off, and actual RPM 0 when reported |
| 3 | Coolant switch | Flood |
| 4 | Block Lube/Declamp while a program runs | Yes. **Changed by F17:** Lube is IDLE-only because grblHAL refuses M64 while jogging. |
| 5 | `PANEL_AUTO_CONTROL` | 0 (off) |
| 6 | Manual Rapid (§6.8) | Jog mode only; B4 held with Jog± gives axis max rate |
| 7 | ZRN after the trigger is released | Continues (one-shot); Feed Hold or both jog buttons stop it |
| 8 | Reset long-press = Unlock | No |
| 9 | Panel pin map and selector wiring | M2, confirmed by the hardware developer |
| 10 | Controller outputs | Not yet supplied |

### New from M1

| # | Item | Default proposed |
|---|---|---|
| N1 | Closed loops (overrides, toggles, coolant) without control | Off without control. Alternative: poll `?` while the link is UP (F2). |
| N2 | Cycle Start routing | The table in F5 |
| N3 | Settings placement | General tab, IDs 9-16 (F10) |
| N4 | MPG step on inch machines | 0.0001 / 0.001 / 0.01 / 0.1 in. These are the same integer steps 1/10/100/1000 in the pendant's units (`GrblComm.cpp:44`). Rotary axes: 0.001 / 0.01 / 0.1 / 1.0 °. |
| N5 | After a controller error | Panel sends only realtime bytes and shows "press Reset"; it never clears errors by itself (F1) |
| N6 | Machine interlock: spindle can't run while the drawbar is released | **Question, open** ("will clarify later", 2026-12-04). The firmware can't guarantee M65 (F19). Tool Declamp disabled until answered. |
| N7 | Recommended controller settings in LIMITATIONS | `$40=1`; `$22` bit 1; `$10` bits 3, 4 and 6 (recommended only, never sent) |
| N8 | `.ioc` and the two builds | **Decided 2026-12-04: USB removed, one build** (section 0). Was: the USB build kept by `#if` guards. |

### Carried over from M0

| # | Item |
|---|---|
| M0-1 | The broken default WSL distro "Ubuntu": leave it, unregister it, or set Ubuntu-CNC as default? |
| M0-2 | Should the workspace root become a git repo tracking `docs/`, `tools/` and `AGENT_PROMPT.md`? (Today only `SmartPendant/` and `PanelMCU/` are repos.) |

---

## 10. Effect on the next milestones

| Milestone | Effect |
|---|---|
| M2 | Unchanged. PROTOCOL, PINMAP and MODES now include the corrections (F16, F17). MODES gets the refusal messages from F1, F2, F4 and F8. |
| M4 | Follows the USB impact list (section 6) with USB removed and one build (section 0), and the RAM plan (section 7). "Both feature-flag states build" no longer applies. |
| M5 | Adds the small GrblComm additions (`Pn:` flags, `H:`, `[SIGNALS:]`, `$22` bit 1, rapid override). Host tests run after them, as CLAUDE.md requires. |
| M6 | Jog streaming follows F13 and F18 |
| M7 | LIMITATIONS collects F1, F2, F9, F17, F19 and F20 |
