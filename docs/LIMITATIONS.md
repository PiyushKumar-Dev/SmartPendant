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
| Overrides don't scale jogs | The feed and rapid override selectors don't change panel jog or MPG speed. Jog speed is `Panel jog feed`; Manual Rapid uses the axis maximum × the rapid selector. | F20 |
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
- RAM is full: the FreeRTOS heap (65824 bytes) took the last free bytes. Programs are loaded into the largest free heap block, so the largest program held in memory is a little smaller than on the USB build; larger programs are streamed from the SD card as before.

## 5. Recommended controller settings (set by the owner, never by the panel)

| Setting | Value | Why |
|---|---|---|
| `$10` | 511 | Report bits 0-8: positions, buffer, line numbers, feed/speed, pin state (`Pn:`), work offset, overrides (`Ov:`), probe, sync on offset change. The panel needs `Pn:` and `Ov:`. Owner sets it (2026-12-07). |
| `$22` | 3 | Homing enabled + single-axis homing commands. Needed for Home mode and ZRN. Owner sets it (2026-12-07). |
| `$40` | 1 | "Limit jog commands to machine workspace for homed axes" (grblHAL `settings.c`): a jog of a homed axis toward a soft limit stops at the limit instead of giving error:15 and closing the command path. Recommendation only. |
