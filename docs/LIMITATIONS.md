# Limitations: what the panel and grblHAL can and cannot do

Milestone M7, 2026-12-07. For the machine owner and anyone who commissions or operates the machine with the operator panel.

grblHAL is **not modified**. Everything below follows from unchanged grblHAL behaviour, verified in its source (ANALYSIS.md, findings F1-F21), or from choices made in the panel firmware. The panel never changes a controller setting; the settings in section 5 are recommendations for the owner to set.

---

## 1. Safety

- **Nothing in this system is safety-rated.** The pendant and the panel are operator controls, nothing more.
- **The panel E-stop input (B0) is monitoring only.** It makes the panel stop sending motion and show "E-stop active". The machine's own E-stop circuit must stop the machine by itself, without the panel, the pendant or the link.
- The panel never bypasses a controller limit, alarm or interlock. It only asks grblHAL to do things, and grblHAL checks them itself.
- **Tool Declamp is not a safety interlock** (MODES.md 6.3). The panel switches the declamp output on only when grblHAL reports the spindle stopped, but that depends on the controller's report, the link and the firmware:
  - grblHAL reports a **measured** spindle speed only with spindle feedback in the controller (an encoder input on the controller, or a VFD spindle that reads its speed back). An encoder wired only to the spindle drive is not seen by grblHAL. Then the reported speed is the commanded one, 0 at once after M5, and the panel can only wait the spin-down time (`Declamp spin-down`, default 5000 ms). Set it longer than the drive takes to stop the spindle.
  - grblHAL never switches an aux output off by itself (F19). If the link, the pendant or the controller stops at the wrong moment, the output can stay on.
  - A spindle drive holds the commanded speed; it does not keep the spindle from **starting** while the drawbar is released. The owner decided (2026-12-07) that the drive with its encoder is the machine's side of the protection. A hardware interlock that blocks spindle start while declamped is still the only protection that doesn't depend on software.

## 2. grblHAL behaviour the panel has to live with

| What | Effect | Where |
|---|---|---|
| A refused command (`error:N`) closes the command path | The pendant sends no more line commands (`$J`, `$H`, `M64`/`M65`, `$B`) until **Reset**. The panel shows "Error N: press Reset". Real-time actions (Reset, Feed Hold, Cycle Start, overrides, jog cancel) still work. | F1 |
| A jog past a soft limit | Refused with error:15, which closes the command path, unless `$40=1` (section 5) | F1 |
| G-code lines are refused while jogging | Lube Inch and Tool Declamp work only in IDLE. An aux output that may be on blocks jogging, because `M65` couldn't switch it off during a jog. | F17 |
| Overrides don't scale jogs | The feed and rapid override selectors don't change panel jog or MPG speed. Jog and ZRN speed is `Panel jog feed` / `Panel ZRN feed` × the rapid selector (owner 2026-12-30); Manual Rapid uses the axis maximum × the rapid selector. | F20 |
| Single-axis homing needs `$22` bit 1 | Home mode sends `$HX`, `$HY`, ... only. Without bit 1 it refuses ("1-axis homing off $22"); the panel **never** sends plain `$H` (all axes). | MODES.md 4.6 |
| The homed state (`H:`) is reported only after homing, at a change, or in a full report | ZRN asks for a full report (0x87) while the state is unknown and refuses until it is known ("Axis not referenced"). | F4 |
| Physical Optional Stop / Single Block / Block Delete switches on the controller | When grblHAL has the switch (`[SIGNALS:]` from `$I`), the panel sends nothing for that function ("ctrl switch"): the byte would land in the line buffer. Until `$I` is read (when the pendant takes control) the toggles wait ("Switches: take control"). | F8, F9 |
| Line commands need MPG control | `$J`, `$H`, `M64`/`M65` and `$B` are sent only while the pendant is in control ("Take control (MPG btn)"). `Panel takes control` (off by default) asks for control when the link comes UP. | AGENT_PROMPT 7 |
| One command in flight, no response timeout | Each jog segment waits for the previous `ok`. A lost `ok` stops the jog stream (the safe direction); the panel cancels and keeps waiting. | F13, F18 |

## 3. Panel behaviour

- **Jog overrun.** If every jog cancel (`0x85`) is lost on the cable, the axis moves at most 2 more segments (about 120 ms of travel). The cancel is repeated while the controller still reports JOG.
- **ZRN keeps going after the button is released** (one-shot). A new Jog press, Feed Hold, Reset, E-stop, a lost link or a mode/axis change stops it.
- **MPG.** The machine never lags the wheel by more than 200 ms of travel at the axis maximum speed; a wheel turned faster than that loses the extra clicks instead of storing them. `MPG counts/detent` (default 4) must match the real wheel: **VERIFY** on the machine (TEST_PLAN section 4).
- **The panel is the master of the overrides** while the link is UP: an override changed on the touchscreen is turned back to the selector position.
- **Coolant follows switch changes only**: a program's M8/M9 and a coolant stop by Reset or alarm are not undone by the switch position.
- **Selector position 1 is "all contacts open"** on every selector: a broken common wire also reads as position 1 (TEST_PLAN Step A checks the common).
- **Link timeout.** The link is LOST after `Panel timeout` (default 100 ms) without a valid frame; panel motion stops and aux outputs are switched off. Presses and wheel motion during an outage are discarded, and held buttons must be pressed again.
- **Settings** of the panel (Settings → General) apply within a second, without a reboot.
- **One handwheel** (MODES.md section 4.7), on the panel. **Without the panel UP and enabled the pendant has no wheel**: a value box is edited with its touch **−** / **+** buttons (one step of the chosen scale per tap; since 0.046.5), menus scroll by touch only, and the jog screen and rotary table can't be moved by wheel. The pendant's own wheel connector (PA15/PB3) is not read.
- The pendant screens move with the wheel only in panel **MPG** mode; to edit values turn the Mode selector off MPG. In MPG mode a screen that claims the wheel (jog screen with an axis picked, rotary table Radius/Z/Arc) takes it over from the panel's axis and step selectors: the status box shows `MPG SCREEN`.

## 4. Pendant on this branch

- **USB is removed.** The pendant's PA11/PA12 carry the panel link. The pendant can't be used as a USB device (no USB host program, no `SEND_DATA_TO_USB`), and its USB-C must not be connected to a PC while the panel cable is plugged in. Firmware updates: SWD, or USB DFU with the panel cable unplugged (BUILD_FLASH.md section 4).
- The panel → pendant direction only is used. The pendant → panel direction is wired but nothing is sent yet (reserved for LEDs).
- RAM is full: the FreeRTOS heap (65768 bytes since 0.046.6) took the last free bytes. Programs are loaded into the largest free heap block, so the largest program held in memory is a little smaller than on the USB build; larger programs are streamed from the SD card as before.

## 4a. The 7" pendant (PendantHMI, ESP32)

The panel logic is the same code as on the 3.5" pendant (sections 2 and 3 apply). What differs:

- **The screens are being ported** (owner, 2026-12-31: every 3.5" screen with all its functions, plus I/O status pages; plan in PendantHMI README "Screens port"). Phases 0 to 3 are in: the frame (header, status box, soft buttons, message box, value box, menu), the pendant buttons, the MPG page (jog with the panel handwheel in panel MPG mode, positions, zero and set position, spindle, Home), the GCODE SENDER page (programs from the SD card, the panel's Cycle Start), the OVERRIDE page and the POWER FEED page. **Not ported yet:** Settings tabs, Probe, Tool offsets, G-code generator (scripts), rotary table, I/O pages: each page shows a stand-in until its phase. Since phase 1 Run/Hold, Stop/Reset/Unlock and the MPG button (P7) send their commands after `g`, as on the 3.5" pendant. The MPG page jogs only the axis picked on it and only with the panel Mode selector on MPG; "Match machine speed limits" and the MPG steps can be changed only from the Settings tabs of phase 4 (defaults until then: off, 0.001/0.005/0.010/0.100 mm). Machine input meanwhile: the operator panel only. The SD card is read only; GCODE SENDER lists the root folder only (no subfolders, as on the 3.5"), keeps a program up to 256 kB in memory and streams a bigger one (the knob can't scroll a streamed program). The panel's Cycle Start is carried out within 100 ms (one UI period). POWER FEED, as on the 3.5": the targets are set to the positions at start (before `g`, all 0), after the controller settings change and when a jog ends; `Go!` jogs X, Y and Z to their targets together, so an axis whose target is old (yellow window) moves too. Check all windows are red before the first `Go!` (TEST_PLAN 8.56); setting the targets when the page is shown is an owner decision, not made.
- **Without the grblHAL link running there is no knob**: the handwheel works as the knob only through PanelCtrl, which runs after `g`, with the panel UP and a valid Mode selector other than MPG. Values can still be changed with the value box - and + buttons.
- **The CRASH message** of the 3.5" pendant (after a watchdog reset) is not ported.
- **The grblHAL link starts only when `g` is sent over the USB serial port**, at every start: until then nothing is sent to the controller and the panel inputs do nothing. A PC on the USB-C port is needed at each power-on in this version.
- **MPG mode is requested by the `0x8B` command only**: the board has no free pin for a mode switch line (TX_CONTROL stays "pin & sw cmd"; the pin part does nothing on the ESP32). The controller enters MPG mode by the command over the framed transport (owner's team, 2026-12-30).
- **Without the MCP23017** the four expander selectors read invalid: the panel reports INPUT_FAULT (`PANEL FLT`) and every panel motion is blocked. Reset, Feed Hold and the overrides still work.
- **Pendant buttons P1-P7** (B12-B18) are the seven 3.5" buttons (PINMAP 4.2). They act only while the panel link is UP (also with an input fault, e.g. without the MCP23017); a button held when the link drops is released without action, and after the link comes back it needs a new press.
- **IO38 carries the controller RX**: R57 (marked NC) must not be fitted, or the line is joined to the touch interrupt. **IO18 carries the controller TX** and also drives the speaker amplifier's LRCLK through R12: the speaker can't be used.
- **Settings are in the ESP32 flash** (NVS), not an EEPROM. Flashing a new firmware keeps them; a value stored before a default changed stays (set Panel jog feed / Panel ZRN feed to 15000 on a board that ran before 2026-12-30).

## 5. Recommended controller settings (set by the owner, never by the panel)

| Setting | Value | Why |
|---|---|---|
| `$10` | 511 | Report bits 0-8: positions, buffer, line numbers, feed/speed, pin state (`Pn:`), work offset, overrides (`Ov:`), probe, sync on offset change. The panel needs `Pn:` and `Ov:`. Owner sets it (2026-12-07). |
| `$22` | 3 | Homing enabled + single-axis homing commands. Needed for Home mode and ZRN. Owner sets it (2026-12-07). |
| `$40` | 1 | "Limit jog commands to machine workspace for homed axes" (grblHAL `settings.c`): a jog of a homed axis toward a soft limit stops at the limit instead of giving error:15 and closing the command path. Recommendation only; the owner's team will set it (2026-12-30). |
