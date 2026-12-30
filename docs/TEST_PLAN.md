# Bench and machine commissioning tests

Status: complete, milestone M7 (2026-12-07). Section 2 (selector test chart) was written first, at the owner's request.

Order: sections 1-4 on the bench (no machine motion), then sections 5-7 on the machine.

Nothing in this document is done by the software developer: every step is done by the owner, on the bench or on the machine.

---

## 1. Before you start

- Both boards are flashed ([BUILD_FLASH.md](BUILD_FLASH.md)) and the panel is wired to the pendant (BUILD_FLASH section 6).
- The controller has `$10=511` and `$22=3` (LIMITATIONS.md section 5).
- Have a multimeter (continuity / beep mode) and a printed copy of section 2.
- Tick each box as you go. Write down anything that does not match: a wrong row means the code table in `PanelMCU/App/config.c` must change. That is a table edit, not a code change.

---

## 2. Selector test chart

The five rotary selectors give a **Gray code**: each position closes a different set of contacts to the switch common (GND). The tables below are generated from the tables in the panel firmware (`PanelMCU/App/config.c`, `GRAY2`/`GRAY3`/`GRAY4`), so they show exactly what the firmware expects.

- **closed** = the contact is connected to the common (the input reads active).
- **open** = not connected.
- Bit 0..3 = the wire to that PanelMCU pin (docs/PINMAP.md section 2.2).

### Step A: meter test (panel power OFF)

Do this first. It checks the switch and the wiring, without any firmware.

1. Switch the panel power off.
2. Put one meter probe on the selector's common (GND).
3. Turn the selector to position 1. Touch the other probe on each bit wire in turn (at the switch terminal or at the BlackPill pin).
4. The meter must beep for every **closed** cell of that row and stay silent for every **open** cell.
5. Tick "Meter OK" and go on to the next position.

**Important:** position 1 of every selector is *all open*. A broken common wire or an unplugged connector also reads as position 1. So also check that the common is really connected: in position 2, bit 0 must beep.

### Step B: with power (controller, panel and pendant ON, machine not moving)

1. Switch the controller, the panel and the pendant on. Wait until the pendant's status box shows the panel link as UP (green).
2. Turn each selector slowly through all positions.
3. **The panel LED must never blink at 2 Hz** while the selector rests on a position. A 2 Hz blink means the panel read a code that is not in its table (an invalid position). It is normal for it to flash briefly *between* two positions.
4. Feed override, Spindle override and Rapid: on the pendant's Override screen, the percentage must follow the selector as in the "Meaning" column. This also works without the pendant in control.
5. On the pendant: **Settings → Info**, row **"Panel inputs"**. It shows the position the pendant reads for every selector: `A` axis, `M` mode, `F` feed override, `R` rapid/MPG step, `S` spindle override, e.g. `A3 M5 F10 R2 S11`; `?` means invalid. It is refreshed once a second. Write what it shows in the "Pendant shows" column. The top line of the status box also shows the mode and axis (e.g. `JOG X`, `MPG Z x100`).

### 2.1 Axis (DPP03 007N20R, 8 positions)

| Pos | Meaning | Bit 0 PA1 | Bit 1 PA2 | Bit 2 PA3 | Meter OK | Pendant shows | OK |
|---|---|---|---|---|---|---|---|
| 1 | X | open | open | open | ☐ | | ☐ |
| 2 | Y | **closed** | open | open | ☐ | | ☐ |
| 3 | Z | **closed** | **closed** | open | ☐ | | ☐ |
| 4 | B | open | **closed** | open | ☐ | | ☐ |
| 5 | C | open | **closed** | **closed** | ☐ | | ☐ |
| 6 | reserved | **closed** | **closed** | **closed** | ☐ | | ☐ |
| 7 | reserved | **closed** | open | **closed** | ☐ | | ☐ |
| 8 | reserved | open | open | **closed** | ☐ | | ☐ |

### 2.2 Mode (DPP03 007N20R, 8 positions)

| Pos | Meaning | Bit 0 PA4 | Bit 1 PA5 | Bit 2 PA6 | Meter OK | Pendant shows | OK |
|---|---|---|---|---|---|---|---|
| 1 | Mode Cancel | open | open | open | ☐ | | ☐ |
| 2 | Single Block | **closed** | open | open | ☐ | | ☐ |
| 3 | Jog | **closed** | **closed** | open | ☐ | | ☐ |
| 4 | MPG | open | **closed** | open | ☐ | | ☐ |
| 5 | ZRN | open | **closed** | **closed** | ☐ | | ☐ |
| 6 | Home | **closed** | **closed** | **closed** | ☐ | | ☐ |
| 7 | reserved | **closed** | open | **closed** | ☐ | | ☐ |
| 8 | reserved | open | open | **closed** | ☐ | | ☐ |

### 2.3 Feed override (DPP03 015J20R, 16 positions)

| Pos | Meaning | Bit 0 PA7 | Bit 1 PB0 | Bit 2 PB1 | Bit 3 PB10 | Meter OK | Pendant shows | OK |
|---|---|---|---|---|---|---|---|---|
| 1 | 10 % | open | open | open | open | ☐ | | ☐ |
| 2 | 20 % | **closed** | open | open | open | ☐ | | ☐ |
| 3 | 30 % | **closed** | **closed** | open | open | ☐ | | ☐ |
| 4 | 40 % | open | **closed** | open | open | ☐ | | ☐ |
| 5 | 50 % | open | **closed** | **closed** | open | ☐ | | ☐ |
| 6 | 60 % | **closed** | **closed** | **closed** | open | ☐ | | ☐ |
| 7 | 70 % | **closed** | open | **closed** | open | ☐ | | ☐ |
| 8 | 80 % | open | open | **closed** | open | ☐ | | ☐ |
| 9 | 90 % | open | open | **closed** | **closed** | ☐ | | ☐ |
| 10 | 100 % | **closed** | open | **closed** | **closed** | ☐ | | ☐ |
| 11 | 110 % | **closed** | **closed** | **closed** | **closed** | ☐ | | ☐ |
| 12 | 120 % | open | **closed** | **closed** | **closed** | ☐ | | ☐ |
| 13 | 130 % | open | **closed** | open | **closed** | ☐ | | ☐ |
| 14 | 140 % | **closed** | **closed** | open | **closed** | ☐ | | ☐ |
| 15 | 150 % | **closed** | open | open | **closed** | ☐ | | ☐ |
| 16 | 160 % | open | open | open | **closed** | ☐ | | ☐ |

### 2.4 Rapid / MPG step (DPP03 003N20R, 4 positions)

| Pos | Meaning | Bit 0 PC14 | Bit 1 PC15 | Meter OK | Pendant shows | OK |
|---|---|---|---|---|---|---|
| 1 | 25 % / 0.001 mm | open | open | ☐ | | ☐ |
| 2 | 50 % / 0.01 mm | **closed** | open | ☐ | | ☐ |
| 3 | 100 % / 0.1 mm | **closed** | **closed** | ☐ | | ☐ |
| 4 | no change / 1.0 mm | open | **closed** | ☐ | | ☐ |

### 2.5 Spindle override (DPP03 015J20R, 16 positions)

| Pos | Meaning | Bit 0 PA15 | Bit 1 PB3 | Bit 2 PB4 | Bit 3 PB5 | Meter OK | Pendant shows | OK |
|---|---|---|---|---|---|---|---|---|
| 1 | 50 % | open | open | open | open | ☐ | | ☐ |
| 2 | 55 % | **closed** | open | open | open | ☐ | | ☐ |
| 3 | 60 % | **closed** | **closed** | open | open | ☐ | | ☐ |
| 4 | 65 % | open | **closed** | open | open | ☐ | | ☐ |
| 5 | 70 % | open | **closed** | **closed** | open | ☐ | | ☐ |
| 6 | 75 % | **closed** | **closed** | **closed** | open | ☐ | | ☐ |
| 7 | 80 % | **closed** | open | **closed** | open | ☐ | | ☐ |
| 8 | 85 % | open | open | **closed** | open | ☐ | | ☐ |
| 9 | 90 % | open | open | **closed** | **closed** | ☐ | | ☐ |
| 10 | 95 % | **closed** | open | **closed** | **closed** | ☐ | | ☐ |
| 11 | 100 % | **closed** | **closed** | **closed** | **closed** | ☐ | | ☐ |
| 12 | 105 % | open | **closed** | **closed** | **closed** | ☐ | | ☐ |
| 13 | 110 % | open | **closed** | open | **closed** | ☐ | | ☐ |
| 14 | 115 % | **closed** | **closed** | open | **closed** | ☐ | | ☐ |
| 15 | 120 % | **closed** | open | open | **closed** | ☐ | | ☐ |
| 16 | 125 % | open | open | open | **closed** | ☐ | | ☐ |

---

## 3. Link and buttons (bench, machine not moving)

Pendant: **Settings → Info** shows the panel rows (refreshed once a second).

| # | Step | Expected | OK |
|---|---|---|---|
| 3.1 | Everything on, wait 2 s | Status box top line green with the mode (e.g. `CANCEL`). Info: "Panel link" `PANEL OK`, "Panel frames" counting up, "Panel CRC errors" 0, "Panel frames lost" 0 or a few at start-up. | ☐ |
| 3.2 | Press and hold each push button in turn; flip each toggle switch | Info "Panel buttons": the digit of that button turns to 1 (left to right B0 ... B11: E-stop, Reset, Opt Stop, Block Delete, Manual Rapid, Jog +, Jog −, Cycle Start, Feed Hold, Coolant, Tool Declamp, Lube). Only that digit. | ☐ |
| 3.3 | Press E-stop (B0) | "Panel buttons" B0 = 1, status box: "E-stop active". Release: back to 0 and the message goes. **This is monitoring only: the machine E-stop circuit must also stop the machine without the pendant (check it separately).** | ☐ |
| 3.4 | Unplug the panel cable at the pendant | Within 0.1 s: top line `PANEL LOST` (yellow), message "Panel link lost". Plug it back: `PANEL OK` again within a second. Info "Panel link losses" went up by 1. | ☐ |
| 3.5 | Switch the panel off and on | `PANEL LOST`, then `PANEL OK` after its start-up (fast LED blink first). | ☐ |
| 3.6 | Settings → General → "Operator panel" → disabled | Top line `PANEL OFF` within a second; panel buttons do nothing. Set it back to enabled. | ☐ |
| 3.7 | Hold Jog + while powering the panel on | The panel reports an input fault (LED double flash, pendant "Panel input fault"); nothing moves. Release: normal. | ☐ |

## 4. Real-time functions (bench, controller connected, machine not moving)

These work also when the pendant is not in control.

| # | Step | Expected | OK |
|---|---|---|---|
| 4.1 | Turn the feed override selector through 10 ... 160 % and the spindle selector through 50 ... 125 % | Override screen follows within a second, never overshoots. | ☐ |
| 4.2 | Mode not MPG: rapid selector 1, 2, 3, 4 | Rapid override 25 %, 50 %, 100 %, unchanged. | ☐ |
| 4.3 | Opt Stop and Block Delete toggles (pendant in control, so `$I` was read) | `Pn:` shows `T` / `L` following the switch; or "ctrl switch" if the controller has its own switch. | ☐ |
| 4.4 | Mode Single Block, then back to Mode Cancel | Single block on in the controller, then off. | ☐ |
| 4.5 | Coolant switch on, off | Flood coolant on, off (only on a change of the switch). | ☐ |
| 4.6 | Feed Hold, Cycle Start, Reset in IDLE | Nothing harmful; Reset clears an error message ("Error N: press Reset"). | ☐ |

## 5. Machine tests (machine powered, axes free, a hand on the machine E-stop)

Start with low speeds: Settings → General → "Panel jog feed" 500 mm/min, "Panel ZRN feed" 500 mm/min. Press the MPG button on the pendant to take control first (or set "Panel takes control" to enabled).

| # | Step | Expected | OK |
|---|---|---|---|
| 5.1 | Mode Jog, axis X, hold Jog + for 2 s, release | X moves + at the jog feed, stops at once on release (less than about 0.12 s of travel after release). | ☐ |
| 5.2 | Jog −, the same | X moves −. | ☐ |
| 5.3 | Hold Jog +, then also press Jog − | Stops. | ☐ |
| 5.4 | Hold Jog +, turn the mode or axis selector | Stops. Pressing again after the change is needed. | ☐ |
| 5.5 | Hold Jog +, unplug the panel cable | Stops within 0.1 s plus at most 2 segments. | ☐ |
| 5.6 | Hold Jog +, press Feed Hold | Stops. | ☐ |
| 5.7 | Hold Manual Rapid and Jog +, rapid selector 1 (25 %) | X at 25 % of its maximum rate (`$110`). | ☐ |
| 5.8 | Repeat 5.1 for Y, Z, and B/C if fitted | Each axis moves in the right direction. | ☐ |
| 5.9 | Mode MPG, axis X, step 1 (x1), turn the wheel one click | X moves 0.001 mm (or 0.0001 in). **If one click moves 4× or ¼× that, "MPG counts/detent" is wrong**: set it so one click is one step (default 4). | ☐ |
| 5.10 | Step 2, 3, 4 | One click = 0.01 / 0.1 / 1 mm. Clockwise = + direction. | ☐ |
| 5.11 | Spin the wheel fast at step 4 and stop | The axis stops within about 0.2 s of the wheel. | ☐ |
| 5.12 | Mode Home, axis X, press Jog + | `$HX`: X homes alone. With `$22` bit 1 off the pendant refuses ("1-axis homing off $22"). | ☐ |
| 5.13 | Mode ZRN, axis X (homed), press Jog +, release | X goes to machine zero and stops there. Press again while moving: stops. An axis not homed: "Axis not referenced". | ☐ |
| 5.14 | Jog an axis to a soft limit | With `$40=1`: stops at the limit. With `$40=0`: "Error 15: press Reset"; Reset clears it. | ☐ |
| 5.15 | Mode Jog (not MPG), pendant on the Override screen or a menu, turn the panel wheel | **Nothing moves.** The pendant value or menu row changes, one step per click. Clockwise should increase the value / move down the list as the pendant's own wheel did; **VERIFY** the direction. | ☐ |
| 5.16 | Open a value box (e.g. Settings → a number), turn the wheel in mode Cancel, then switch to MPG and turn | Cancel: the number changes. MPG: the number doesn't change, the axis jogs. | ☐ |
| 5.17 | Pendant jog screen, axis X selected, mode Cancel, turn the wheel | **Nothing moves.** Then mode MPG: status box `MPG SCREEN`, X jogs with the wheel as with the pendant's old wheel (faster turning = faster feed; on a lathe clockwise moves X toward the work). Unpick X on the screen: status box back to `MPG <panel axis>`, the panel axis jogs. | ☐ |
| 5.19 | Mode MPG, jog screen with X picked, spin the wheel, then while X still moves: unpick X / turn the Mode selector / press Feed Hold | X stops each time (jog cancel); the panel's own MPG starts only after the machine has stopped. | ☐ |
| 5.20 | Rotary table screen, mode MPG: focus Z, then Radius, then Arc length, turn the wheel a few clicks each | Z jogs; the tool moves to the new radius; the tool moves along the arc. Focus Center X: the wheel jogs the panel's axis (mode MPG) / changes center X (other modes). | ☐ |
| 5.21 | Panel unplugged (or Panel disabled). Settings: open a number value box, pick each scale, tap − and + several times; open a list setting and tap − and + past both ends; Ok, then reopen; repeat and Cancel | each tap changes the value by the picked scale; the value stops at its min and max; a list steps one item and stops at the first and last; Ok saves, Cancel keeps the old value. With the panel UP in a non-MPG mode the wheel and the buttons both work. | ☐ |
| 5.18 | Unplug the panel cable, turn the wheel; plug it back | Nothing changes while LOST, no jump in a value after the link is back. | ☐ |

## 6. Aux outputs and noise (machine)

Lube and Declamp ports: Settings → General → "Lube aux port", "Declamp aux port" (`-1` = disabled). They must be the controller's aux output numbers the devices are wired to.

| # | Step | Expected | OK |
|---|---|---|---|
| 6.1 | IDLE, hold Lube | Lube output on while held, off on release. In a program or while jogging: refused ("Lube: only when idle"). | ☐ |
| 6.2 | Mode Jog, spindle running, hold Tool Declamp | Refused: "Declamp: spindle on". The drawbar stays clamped. | ☐ |
| 6.3 | Stop the spindle (M5) and **at once** hold Tool Declamp | **Tells which spindle feedback grblHAL has.** "Declamp: wait spindle" = no measured speed: the panel waits "Declamp spin-down" (default 5000 ms) after the stop; set it longer than the drive needs to stop the spindle. Declamp at once after the spindle shows 0 rpm = the controller measures the speed. Write down which: ________ | ☐ |
| 6.4 | After the wait, hold Tool Declamp; release | Declamp on while held, clamp on release. | ☐ |
| 6.5 | Declamped, try to start the spindle from the pendant | The panel clamps at once (the output goes off when the spindle reports on). **The spindle can still start: this is not an interlock (LIMITATIONS.md section 1).** | ☐ |
| 6.6 | Unplug the panel cable while holding Lube | Output goes off. | ☐ |
| 6.7 | Spindle at maximum speed for 10 minutes, coolant pump and axis motors running | Info: "Panel CRC errors" and "Panel link losses" don't grow (a few CRC errors are harmless; link losses mean the cable needs better routing or shielding, BUILD_FLASH section 6). | ☐ |

## 7. Program run (machine)

| # | Step | Expected | OK |
|---|---|---|---|
| 7.1 | Load a program in Program Sender, press Cycle Start on the panel | The program starts, the same as the pendant's own Run. | ☐ |
| 7.2 | Feed Hold, then Cycle Start | Pauses, resumes. | ☐ |
| 7.3 | Turn the feed override while running | Feed follows. | ☐ |
| 7.4 | Press Jog +, Lube, Declamp while running | Nothing happens (refused; Lube shows "Lube: only when idle"). | ☐ |
| 7.5 | Reset while running | Program stops (controller soft reset). | ☐ |

---

## 8. Pin map P5 (MCP23017 + I2C link to the ESP32), bench, machine not moving

Only for the P5 build ([PINMAP.md](PINMAP.md) section 4). Do sections 2-4 as well; the selector chart of section 2 is the same, only the pins differ.

| # | Step | Expected | OK |
|---|---|---|---|
| 8.1 | Panel powered, ESP32 not connected | LED steady on (nobody reads the frames). Double flash instead: the MCP23017 doesn't answer, so check its wiring, 3.3 V, pull-ups and address pins. 2 Hz blink: set every selector to a real position. | ☐ |
| 8.2 | I2C scan from the ESP32 with the panel connected | 0x42 answers, plus the board's own devices (touch 0x5D or 0x14, 0x18). Nothing else at 0x42 before the panel is connected. | ☐ |
| 8.3 | ESP32 with the PendantHMI bring-up firmware, serial monitor at 115200 baud on its USB-C | Panel LED back to the short flash once a second. Monitor line: `PANEL OK`, `frames` counting up, `crc 0`, `lost 0`; `rd_err` stays 0 or nearly. | ☐ |
| 8.4 | Turn Axis, Mode, Feed and Spindle selectors through every position; press each button; turn the handwheel | Each position reads as in the section 2 chart (`axis`/`mode`/`feed`/`step`/`spindle` on the monitor line); each button sets its digit in `btn` (B0 on the right); `mpg` counts 4 per click, up one way and down the other. | ☐ |
| 8.5 | Pull the MCP23017 SDA wire (or its 3.3 V) | Within 10 ms: the four expander selectors invalid, input fault (double flash, pendant "Panel input fault"); Reset and Feed Hold still work. Rapid/MPG step still reads. | ☐ |
| 8.6 | Reconnect it | Within about 0.2 s the selectors read again and the fault clears. | ☐ |
| 8.7 | Pull the ESP32 SDA or SCL wire, then reconnect | The ESP32 reports the panel link lost within its timeout, then OK again. No motion while lost. | ☐ |
| 8.8 | Press E-stop and Feed Hold while the expander is disconnected | Both still report: buttons are on BlackPill pins. | ☐ |
| 8.9 | ESP32 with the PendantHMI display bring-up firmware (commit ad00d8b on), panel connected | Monitor: `PSRAM: found`, `PCA9557: start sequence done`, scan shows 0x18, 0x42, 0x5D, then `Display: on`. Screen lights within about 2 s: the link state box (green `PANEL OK`, orange `PANEL FLT` without the MCP23017), 12 button boxes, 5 selector boxes, MPG and counters, the same values as the monitor line. Picture steady, no drift or flicker (PendantHMI df17727 on: ESP-IDF RGB driver, bounce buffer, 15 MHz; the earlier LovyanGFX build at 24 MHz drifted, bench 2026-12-26). If the edges sparkle or the picture is one pixel off, note it: the pixel clock edge is the setting to change. | ☐ |
| 8.10 | Touch the four corners and the centre of the screen | A blue dot follows the finger; `Touch: x y` reads about 0,0 top left, 799,479 bottom right, 400,240 centre. If an axis is mirrored, note which. Monitor `touches` counts each touch. | ☐ |
| 8.11 | With the screen running, repeat 8.3/8.4 | The link stays up: `lost 0`, `crc 0`, `rd_err` 0 or nearly; buttons and selectors change on the screen within 0.1 s. | ☐ |
| 8.12 | Panel firmware PanelMCU 1238a65 on. Press RST on the ESP32 board 4 times, waiting for the screen each time | Each time the link is back(`PANEL FLT`/`PANEL OK`, `frames` counting) within about 1 s, without power cycling the panel. Before 1238a65 the panel's I2C target could stay deaf after an ESP32 reset(frames 0, `rd_err` rising) until the BlackPill was power cycled(bench 2026-12-26). | ☐ |
| 8.13 | PendantHMI with the logic port(settings in flash, GrblComm task, no grblHAL UART pins). Power on twice, watching the serial monitor | First start: `settings: defaults written, grbl: no UART pins`; second start: `settings: OK, grbl: no UART pins`. Screen, touch and panel link as in 8.9-8.12; no restart loop(the tasks run). Nothing is connected to grblHAL and nothing is sent. From the panel task build on the texts are `settings: ..., transport: plain, grbl: link off (send g)`. | ☐ |
| 8.14 | PendantHMI with the panel task(panel logic on the ESP32, grblHAL link off until `g`), panel connected, **no controller wire**. Watch the monitor; press buttons, turn selectors and the handwheel | As 8.11: the link stays up, the screen follows the inputs. The line ends `grbl: link off (send g) \| -`. No panel message appears and nothing is sent: the panel logic does not run before `g`. Touch keeps working while the panel is read(both on one I2C bus). | ☐ |
| 8.15 | Still no controller wire. Send `g` | `grbl: starting the link, UART1 TX IO18 RX IO38, transport: plain`; then the line shows `-----`(no answer). No restart, screen and panel link unchanged. Send `g` again: `grbl: link already running`. | ☐ |
| 8.16 | Before wiring, board unpowered: look at R57 next to the GPIO_D connector, and find R12 | R57 not fitted(empty pads). If it is fitted, stop: IO38 is joined to the touch INT line; report it. R12 found(0R, marked on the board). It is a 0 ohm link: both pads are IO18 while it is fitted. Send a photo of both before soldering. | ☐ |
| 8.17 | Wire Option B(PendantHMI README "grblHAL link"): to the 3-pin "Serial" header of the T41U5XBE: J7 pin 1(IO38) to Teensy pin 1(TX), a pad of R12(IO18) to Teensy pin 0(RX), J7 pin 4 to GND. Controller powered, **motor power off**. Send `f`, press RST on the ESP32, then send `g` | After `f`: `stored transport: framed`. After RST: `transport: framed`. After `g`, within about 1 s the line shows the controller state(`Idle` or `Alarm`) instead of `-----`. The serial monitor still works over USB-C. If it stays `-----`: send `p`, RST, `g`; if plain answers but framed doesn't, note it(the framed plugin isn't on this serial port). | ☐ |
| 8.18 | Same setup. Do section 4(real-time functions) with the panel buttons | As section 4. The panel message(end of the line) shows what the panel did. Motor power stays off. Machine tests(section 5) only after this passes. | ☐ |
| 8.19 | PendantHMI with the status-only Machine screen, before `g` | The Machine screen at start: state `OFF`, positions `---`. Touching the indicators does nothing. Press each panel button: its indicator lights while held(only while the panel link is UP). TEST shows the bench screen, MACHINE goes back. (From the phase 0 operator UI on: open Machine from the I/O page menu; PAGES goes back, Panel test is in the menu.) | ☐ |
| 8.20 | Pull the panel SDA wire | Link box red within about 0.2 s, every indicator dark, `Panel: no link`. Wire back: indicators follow the buttons again. | ☐ |
| 8.21 | Controller connected as 8.17, `g`, **motor power off**. Flip the panel COOLANT, OPT STOP and BLOCK DEL switches | Each indicator shows `ON`/`OFF` as the controller reports it, and follows each switch change. | ☐ |
| 8.22 | Same, Mode selector on Jog, Axis X, take control. Settings: Panel jog feed 15000(the board kept 1000 from its first start). Rapid selector on each position, hold JOG + briefly | The jog feed follows the rapid selector: 25 %, 50 %, 100 % of 15000 mm/min, clamped to the axis maximum(`$110`). Position 4 keeps the last speed. Motor power stays off: watch the state and the counting only. | ☐ |
| 8.23 | PendantHMI with the Settings screen. Watch the monitor at start | `LVGL memory: N of 131072 bytes used (P%)`: note P. Above 85 % report it. | ☐ |
| 8.24 | Machine screen: SETUP. Tap Transport, then UART Baud Rate six times; tap Panel jog feed, type 0, OK; type 2000, OK | Transport changes Plain/Framed; the baud rate goes round 9600 ... 230400 back to the start(leave it at 115200). Jog feed 0: "Out of range", the box stays; 2000: stored, the row shows `2000 mm/min`, the top line `Stored: Panel jog feed`. | ☐ |
| 8.25 | Power off and on; SETUP again | The values of 8.24 are kept(transport, baud, jog feed). After `g`, change Transport: the row shows `(reboot)`. | ☐ |
| 8.26 | Panel protocol VER 2: flash PanelMCU 0.2 (P5 image) and PendantHMI together. First try the **old** PanelMCU with the new PendantHMI | Old panel: `PANEL VER?` (frames of another protocol version arrive), `frames 0`; nothing acts. That is the expected refusal of a VER 1 panel. Then flash PanelMCU 0.2: `PANEL OK` within about 1 s. | ☐ |
| 8.27 | Wire the 7 pendant buttons (PINMAP 4.2: P1 PA7, P2 PB0, P3 PB1, P4 PA15, P5 PB4, P6 PB5, P7 PA9, each NO contact to GND). Press each one | Monitor `P7..P1` shows a 1 at the button's place while held (P1 on the right); TEST screen: boxes B12 P1 ... B18 P7 green while held. Nothing else changes: no panel message, the controller sees nothing. (From the phase 0 operator UI on they are the 3.5" buttons: 8.30-8.35.) | ☐ |
| 8.28 | Hold P4 (or any pendant button) and power the panel on; release it after the screen shows the link | `PANEL FLT` (input fault) while held, `PANEL OK` after release. A stuck button blocks panel motion, like B1-B11. | ☐ |
| 8.29 | SD card (PendantHMI with the SD bring-up). Put a FAT32 micro SD card with a few files and a `Scripts` folder in the board's slot, press RST | Monitor at start: `SD: SDHC, <size> MB, <used> MB used` (or `SD`/`MMC` for small cards). Send `d`: the root files with their sizes, then `/Scripts`. The files on the PC afterwards are unchanged (nothing is written). Without a card: `SD: no card(or not readable)`; put one in and send `d`: it is found. | ☐ |
| 8.30 | PendantHMI screens port phase 0 (operator UI), panel connected, **no `g`**. Power on, watch the monitor and the screen | The operator UI at start: header `MPG` between `<` and `>`; status box `OFF`, `grblHAL link off (send g)`, the panel text on the top line (yellow `PANEL FLT` without the MCP23017, green mode text with it); soft buttons `Run` and `Reset`; the page shows `MPG`, `Not ported yet: phase 1 ...`, `Last button: -`, `Knob: 0`. Monitor `LVGL memory: N of 131072 bytes used (P%)`: note P, report it above 85 %. (Phase 1 on: the MPG page is the real page, 8.36.) | ☐ |
| 8.31 | Press P5 (Side Right Up) repeatedly, then P3 (Side Left Up); then the same with the `<` `>` touch buttons; tap the page name | Each press moves one page when released: MPG, OVERRIDE, POWER FEED, ROTARY TABLE, GCODE SENDER, GCODE GENERATOR, SETTINGS, I/O (no PROBE before the controller reports a mill). No wrap: `>` on I/O and `<` on MPG do nothing. `<`/`>` drawn pressed while P3/P5 is held. The name opens the list of pages; a page in it is shown, a tap beside the list closes it. | ☐ |
| 8.32 | On a stand-in page press and hold each of P1, P2, P4, P6, P7 | P1: the left soft button drawn pressed while held; P2: the right one. `Last button:` shows `Face Left pressed`/`released`, `Face Right ...`, `Side Left Down ...`, `Side Right Down ...`, `USR ...`. Phase 0: nothing is sent and nothing else changes (Run/Reset/MPG do nothing). Touching the soft buttons and MPG: drawn pressed, nothing else. (Phase 1 on: still nothing is sent before `g`; after `g` the buttons send their commands, 8.42.) | ☐ |
| 8.33 | I/O page. Tap the menu rows, then use P1 (Select) and P2 (Cancel). Open each test: Message box (P1/P2 and touch), Value box number (`-`, `+`, the three scale buttons, Ok/Cancel), List box, then each bench screen | A tapped row turns blue; P1 held: the row green, P2 held: red; P1 released opens the row's test. Message box: Continue/Cancel close it, the result line says which; while it is open P3/P5 and the menu do nothing. Value box: starts at `12.345 mm`; `-`/`+` step by the selected scale (0.001/0.010/0.100 mm), stops at -100.000 and 100.000; Ok shows `Value box: Ok, value <counts>`, Cancel `Value box: Cancel`. List box: Flood/Mist/None, one per step. Machine, Panel test and Link settings open; Machine's PAGES returns to the operator UI. | ☐ |
| 8.34 | Hold P1 and pull the panel SDA wire; release P1; reconnect; then press P1 once more | When the link drops the soft button is drawn released and nothing acts (`Last button: Face Left cancelled`). Presses while the link is down are dropped. After the link is back, P1 (still held or pressed again) acts only on a new press. The status box top line shows the link state (`PANEL LOST`, then back). | ☐ |
| 8.35 | With the MCP23017 and the controller (8.17), **motor power off**: send `g`. Mode selector on Jog, turn the handwheel on a stand-in page; open the Value box test and turn it again; then Mode selector on MPG and turn it | After `g`: the header gets PROBE on a mill, loses ROTARY TABLE on a lathe (first page shown again); `WORK OFFSET` message if the controller doesn't report work offsets. Wheel on Jog: `Knob:` counts one per detent; in the value box each detent steps the value (and nothing moves). On MPG the knob doesn't count (the wheel is PanelCtrl's MPG). Phase 0: Run/Stop and MPG still send nothing (state unchanged). (Phase 1 on: 8.42.) | ☐ |
| 8.36 | PendantHMI screens port phase 1 (MPG page), panel connected, **no `g`**. Look at the MPG page; tap the X position, then tap it again; tap the spindle box; tap each scale button; tap `<0>`, CW, START, the soft buttons and MPG | Rows X, Y, Z (3 until the controller reports its axes): name, position `0.000 mm`, `<0>`. Right: four scale buttons, the spindle box `SPINDLE` with its speed and `RPM`, CW and START, the version line. `<0>`, CW and START are grey (disabled: not in control). First tap on X: its border turns green, the scale buttons show the metric MPG steps of the settings (default 0.001, 0.005, 0.010, 0.100 mm; the third pressed). Second tap: the value box opens and closes again at once (not in control, as on the 3.5" pendant). Spindle tap: its border green, X back to red, scales `1 rpm` ... `1000 rpm`. Scale buttons: one pressed at a time. Nothing is sent before `g`: the soft buttons and MPG do nothing. | ☐ |
| 8.37 | With the MCP23017 and the controller (8.17), **motor power off**: `g`, take control with P7 (MPG button green). On the MPG page tap `<0>` of X; tap X twice, enter 10.000 in the value box, Ok | Positions follow the controller (as the Machine screen shows them). `<0>`, CW and START are active in Idle. `<0>`: X shows `0.000` (the controller's work offset changes, `G10 L20 P0 X0`). Value box: starts at the current X; Ok: X shows `10.000`. Cancel changes nothing. | ☐ |
| 8.38 | Same, **motor power off**. Panel Mode selector on MPG. On the MPG page tap X (green), scale 0.010 mm; turn the handwheel slowly forward 10 detents, then back 10 | State `Jog` while turning; X counts 0.010 per detent forward and back to where it started; it stops when the wheel stops (no running on). Turn fast: all steps arrive ("Match machine speed limits" is off by default; its Settings tab comes in phase 4). With no axis picked (go to another page and back: no axis picked), the wheel is the panel's own MPG on the panel Axis selector, as before phase 1. | ☐ |
| 8.39 | Same, X picked, turn the wheel and while it turns move the Mode selector to Jog; then turn the wheel again; tap the spindle box and turn it | The jog stops at once when the selector leaves MPG (the panel cancels the jog); after that the wheel moves nothing (it is the knob, and knob clicks never jog). Spindle picked: each detent changes the spindle speed shown by the selected rpm step, between the controller's minimum and maximum; nothing is sent while the spindle is off. | ☐ |
| 8.40 | Spindle power off (or the spindle free to run), motor power off. On the MPG page press CW to choose CCW, START, turn the wheel with the spindle picked (Mode selector not MPG), then STOP | CW/CCW changes only while the spindle is stopped (grey while it runs). START: the controller reports the spindle on in the direction chosen, the button reads STOP. Each detent sends the new speed at once (the controller's programmed speed follows); the shown speed isn't overwritten for 1 s after a change. STOP: the spindle off, START again. With a speed override not 100 %, a tap on the spindle box sets it back to 100 % (and re-sends the speed only while the spindle runs). | ☐ |
| 8.41 | Controller with homing enabled (`$22`), motor power off. Show the MPG page; tap the middle soft button `Home`; then go to another page | Three soft buttons: Run, Home, Stop. Home sends `$H`: the state goes `Home` (then an alarm, as no switch is reached with the motors off - expected; clear it with Reset/Unlock). On other pages the middle button is gone and the two soft buttons are half the width again. Without homing enabled there is no Home button. | ☐ |
| 8.42 | Phase 1 frame commands, motor power off: in Alarm press P2 (Face Right, `Unlock`); press P7 twice; with the controller Idle press P1 (`Run`) | P2: Unlock - the state goes Idle (`Reset` on a critical alarm). P7: control released (button grey), then taken again (green; red while waiting). P1 in Idle: cycle start, nothing to run, the state stays Idle. Touching the soft buttons and MPG does the same. | ☐ |
| 8.43 | Lathe controller only (mode of operation lathe). MPG page: tap the X name button twice; pick X, Mode selector MPG, turn the wheel forward | The X window shows `Radius` or `Diameter` and each tap toggles it (G8/G7). Forward (clockwise) on X moves X negative (towards the work), as on the 3.5" pendant; Z forward moves Z positive. | ☐ |
| 8.44 | GCODE SENDER (phase 2). On a FAT32 SD card, in the root folder: `SMALL.NC` (about 20 lines, some with `N10`-style numbers, `;` and `( )` comments, an empty line), `A.gcode`, `B.tap`, `README.txt`, a folder `X.nc`. Put it in, power on, **before `g`** show the GCODE SENDER page, tap Open, then Cancel | Three soft buttons: Run (grey), Open, Stop. Open: a list of `SMALL.NC`, `A.gcode`, `B.tap` with their sizes in bytes; no `README.txt`, no folder. Cancel: `; Cancel pressed in open dialog`. Nothing is sent (state `OFF`). | ☐ |
| 8.45 | Open, select `SMALL.NC`; after `g`, Mode selector not MPG, turn the handwheel (knob) a few detents, then back to the first line | The program with a blue filled selector on the first line; `N10`-style numbers are gone, comments stay. `Available memory:` shows a number. The knob moves the selection; Run is grey unless the first line is selected (and the controller in control, Idle, no error). | ☐ |
| 8.46 | Copy a file over 256 kB (e.g. 20000 lines `G1 X1 F100`) as `BIG.NC` and a file with one line of 81 characters as `LONG.NC`; Open each | `BIG.NC`: `CHECKING PROGRAM` box for a moment, then the first lines with a red selector; the knob doesn't move it. `LONG.NC`: `; Line N is longer` / `; than 80 characters!` with the right line number; Run stays grey. | ☐ |
| 8.47 | **Motor power off**, controller Idle, in control (P7 green). Load `SMALL.NC`, press Run (P1). While it runs turn the knob, tap SPEED and turn it, tap F and M | The controller gets the lines (`N1...`, `N2...`, the positions in the program), the selector follows the line it executes (filled) - or, with line numbers off in `$10`, the line sent next (a frame). FEED and SPEED get red borders, FEED green; the knob changes the feed override (10 % steps past 10 detents, then 1 %), after the SPEED tap the spindle override. F and M toggle flood and mist (green while on). `<`, `>`, P3, P5, the page list and MPG do nothing, Open is grey. At the end: Idle, selector on the last line (filled), Open back, overrides grey-blue. | ☐ |
| 8.48 | Run `SMALL.NC` again (select the first line), press Stop (P2) half way; then try Run without going to the first line | Streaming stops, the controller stops (the frame's Stop); Run is grey until the first line is selected. A program never starts again by itself, also after leaving the page and coming back. | ☐ |
| 8.49 | A program with an unsupported word (e.g. line 3 `G1 X1 Q9`), Run | After line 3 is refused: `PROGRAM STOPPED` (command not acknowledged, check position). Nothing after it is sent. Run stays grey until Stop/Reset/Unlock clears the error. | ☐ |
| 8.50 | **Motor power off.** Run `BIG.NC` (streamed); after a few seconds pull the SD card out | The selector (red) follows the executed line, the rows move under it. When the card is pulled: `PROGRAM STOPPED` (file read error), nothing more is sent. Put the card back: Open lists the files again. | ☐ |
| 8.51 | Controller set up for a manual tool change by the owner. **Motor power off.** Run a program with `M6 T2` in the middle | At M6 the state goes `Tool`, the program waits (nothing more is sent); the pendant acknowledges the tool change once. Cycle Start (or the controller's own) continues the program to the end. | ☐ |
| 8.52 | Panel Cycle Start (MCP23017 needed): on the GCODE SENDER page with `SMALL.NC` loaded and Idle; then on the MPG page | On the sender page it starts the program (the same as Run, 7.1); on another page it is the real-time cycle start. While the program runs, panel Lube/Declamp refuse (`Lube: only when idle`, 7.4). | ☐ |
| 8.53 | OVERRIDE (phase 3), **before `g`**. Show the OVERRIDE page, tap FEED, turn the knob, tap SPEED, tap `100%`, FLOOD, MIST | Axis positions on top; FEED and SPEED windows with red borders (none chosen at first), `0%` before the link runs. A tap turns the window's border green (the other red). Knob, `100%`, FLOOD and MIST send nothing (state `OFF`). Soft buttons: the frame's Run and Reset. | ☐ |
| 8.54 | Same after `g`, in control, motor power off. Tap FEED, turn the knob 25 detents forward quickly; then 3 back; tap `100%`. The same with SPEED. Then FLOOD and MIST twice each | FEED follows the controller's feed override: +10 %, +10 %, then +1 % steps (one step per 100 ms) to 125 %, then 122 %; `100%` sets it back to 100 %. SPEED the same with the spindle override. FLOOD/MIST toggle the coolant: the text green while it is on. Leaving the page drops clicks not sent yet. | ☐ |
| 8.55 | POWER FEED (phase 3), **before `g`**. Show the POWER FEED page; tap X, turn the knob; tap each scale button; tap FEED and turn the knob far both ways; press `Go!` | Rows X, Y, Z: target (red border), position and difference. Scale buttons `0.001 mm`, `0.01 mm` (pressed at start), `0.1 mm`. X tap: border green; the knob changes the X target by the pressed scale, the difference follows; X turns yellow when another window is chosen. FEED (green when chosen) stops at 1 and 10000 `mm/min`, starts at 300. Soft buttons `Go!` and `Reset`; `Go!` does nothing. Nothing is sent. | ☐ |
| 8.56 | After `g`, in control, Idle, **motor power off**. Before changing anything look at the targets; then tap Y, `Current` | **Every target window red and every difference 0 before any Go.** If one is yellow, note which and report it (LIMITATIONS 4a). Soft buttons `Go!` and `Current` in Idle. `Current` sets the Y target to the Y position (difference 0). | ☐ |
| 8.57 | Same, **motor power off**. Choose X, scale 0.1 mm, knob +10 (target +1.000 mm), FEED 100; press `Go!` (P1); press it again. Then set X +1.000 mm again, `Go!`, and press P2 half way | One jog: state `Jog`, the X position counts to the target at 100 mm/min, the other axes stay. When the jog ends (Idle) all targets are set to the positions (red, difference 0); the second `Go!` moves nothing. While it runs P1/P2 are the frame's Hold and Stop: Stop ends the jog, Idle again, targets at the positions. | ☐ |
| 8.58 | Lathe controller only: POWER FEED page; on the MPG page toggle Radius/Diameter, come back. Imperial (`$13=1`, owner): the scale buttons and FEED | The X target window shows `Radius` or `Diameter`, as the controller's mode. Imperial: `0.0001 inch`, `0.001 inch`, `0.01 inch`, positions in inch, FEED in `inch/min`. | ☐ |
