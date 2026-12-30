# Operating modes: what the panel does

Milestone M2, 2026-12-04; updated 2026-12-06 to the owner's second answers (ANALYSIS.md section 0: status polling without control, Manual Rapid, the Tool Declamp software interlock, aux port check); updated 2026-12-07 to what M6 implements (sections 4.3-4.6, 6 and 8). This is the behaviour PanelCtrl implements in M5 (non-motion) and M6 (motion).

Sources:
- AGENT_PROMPT §6 and §7;
- the corrections found in M1 ([ANALYSIS.md](ANALYSIS.md), findings F1-F21);
- the owner's answers of 2026-12-04 (ANALYSIS.md section 0).

Items marked **DEFAULT — CONFIRM** are working defaults: the owner raised no objection, and any of them can still be changed.

Nothing here is safety-rated. The panel E-stop input (B0) is **monitoring only**; the machine's E-stop circuit must stop the machine by itself. The panel never bypasses a controller limit, alarm or interlock. It only asks grblHAL to do things that grblHAL then checks itself.

---

## 1. What PanelCtrl works from

| Input | From |
|---|---|
| Buttons, press counters, selectors, MPG count, flags | STATUS frames ([PROTOCOL.md](PROTOCOL.md) section 3.1), through PanelLink |
| Link state UP / LOST | PanelLink ([PROTOCOL.md](PROTOCOL.md) section 6.2) |
| Controller state, `Pn:`, `Ov:`, `A:`, `H:`, control (MPG mode), last command result | `GrblComm`. While the panel link is UP, GrblComm polls `?` also without control (N1, decided 2026-12-06), so these values are fresh. |

PanelCtrl runs every 10 ms in PanelLink's task, not in the Application task, which can block for a long time (F6).

**Frame trust** ([PROTOCOL.md](PROTOCOL.md) section 6.3):
- Stopping actions act on the first valid frame (PanelLink's `latest` view).
- Starting actions act only once the next frame confirms the same value (PanelLink's `confirmed` view, `Application/PanelLinkCore.h`). After a link loss the confirmed selectors start invalid and the confirmed buttons released, until two consecutive frames agree.
- Motion needs both views to agree.

Below, "**press**" means the button's press counter advanced: in the newest frame for Reset and Feed Hold, in the confirmed view for everything else. A short tap counts even if the button is already released when the confirmation arrives (changed in M5 from "still held"). "**held**" means the button's level is active in the confirmed frames.

---

## 2. Global gates (checked every cycle, in this order)

| # | Condition | What happens |
|---|---|---|
| 1 | **Link LOST**, or no valid frame yet | Send `0x85` (jog cancel) if a panel jog is running. Try to switch off any aux output the panel switched on (section 6.6). No panel commands. Show "Panel link lost". **Recovery:** 3 consecutive valid frames, Jog + and Jog − both released, MPG count re-baselined (wheel motion during the outage is discarded), press counters re-baselined. |
| 2 | **E-stop** (B0 active), **INPUT_FAULT**, or the controller in ALARM or E-stop (`Pn:E`) | Cancel the jog. No motion, no aux output on, no Cycle Start, no coolant on. Reset, Feed Hold, overrides and switching things off still work. Show "E-stop active" or "Panel input fault" (ALARM is already in the state field). |
| 3 | **Reset** press | `GrblComm::Reset()` (0x18) at once. Clears local jog state. In ALARM after a reset, unlocking stays on the touchscreen: **DEFAULT — CONFIRM**, no long-press unlock. |
| 4 | **Feed Hold** press | `Hold()` at once. Never blocked by anything below. |
| 5 | **Controller error**: the last command result isn't OK (F1) | Only realtime bytes are sent (Reset, Hold, Run, jog cancel, overrides). Line commands (`$J`, `$H`, `M64`/`M65`, `$B`) are not sent. Show "Controller error N — press Reset". The panel never clears the error by itself (N5). |
| 6 | **Motion** (Jog, MPG, ZRN, Home) | Only in the matching mode, only from a press or a held button, only when `IsInControl()` and the controller state allows it (section 4) |
| 7 | **Cycle Start** | Section 5.1 |
| 8 | **Overrides, toggles, coolant, aux** | Only while the state isn't UNKNOWN. Overrides, Optional Stop (`0x88`) and coolant are realtime bytes and work **also without control**: the status is polled while the link is UP (N1, decided 2026-12-06). Block Delete (`$B`, a line command) and the aux outputs need control. Aux outputs have their own rules (section 6). |

**Mode or axis change** (confirmed new selector position, or a change to or from invalid):
- send `0x85` if a jog is running;
- drop MPG counts not yet sent;
- switch off held aux outputs;
- **forget held buttons**: a button that is held across the change must be released and pressed again before it does anything.

**Not in control** (`PANEL_AUTO_CONTROL = 0`, the default, §7): a command that needs control isn't sent. The panel shows "Press MPG to take control". With `PANEL_AUTO_CONTROL = 1` the panel calls `GainControl()` when the link comes UP and the mode isn't Mode Cancel. No grblHAL setting is changed either way.

---

## 3. Selectors

| Selector | Position → meaning | Invalid (0xFF), reserved, or not available |
|---|---|---|
| Axis | 1 X, 2 Y, 3 Z, 4 B, 5 C; 6-8 reserved | No motion. Running jog cancelled. Show "Axis selector invalid". B and C count only if the controller reports those axes (`[AXS:]` letters); otherwise "Axis not available". |
| Mode | 1 Mode Cancel, 2 Single Block, 3 Jog, 4 MPG, 5 ZRN, 6 Home; 7-8 reserved | Treated as Mode Cancel, plus "Mode selector invalid" |
| Feed override | Position n → 10·n % (10-160 %) | Keep the last valid target |
| Rapid / MPG step | Not MPG mode: 1 → 25 %, 2 → 50 %, 3 → 100 %, 4 → no change. MPG mode: step 1 → 0.001, 2 → 0.01, 3 → 0.1, 4 → 1.0 mm. Inch machines: 0.0001 / 0.001 / 0.01 / 0.1 in (N4). Rotary axes: 0.001-1.0 °. | Not MPG mode: keep the last valid rapid target. MPG mode: no MPG motion; counts are dropped. |
| Spindle override | Position n → 45 + 5·n % (50-125 %) | Keep the last valid target |

The panel decodes Gray codes into positions with its own tables (M3, configurable). The wire carries positions only.

---

## 4. Modes

### 4.1 Mode Cancel (1)

- No panel motion of any kind.
- A running program is **not** stopped.
- Reset, Feed Hold, Cycle Start, overrides, toggles, coolant and Lube Inch work as in section 5.

### 4.2 Single Block (2)

- **Entering:** make sure grblHAL single block is on. If `Pn:` has no `Q`, send `0x89`. Re-check after the next status report.
- **Leaving:** make sure it is off, the same way.
- Cycle Start then steps one block at a time (grblHAL behaviour).
- If the controller has a physical single-block switch (`Q` in `[SIGNALS:]`, F8), nothing is sent, because grblHAL would not take the byte as a command (F9). Show "Sgl block: ctrl switch".
- Realtime byte: works without control (gate 8). Needs `[SIGNALS:]` known, as section 5.2.

### 4.3 Jog (3)

| Jog + | Jog − | Result |
|---|---|---|
| held | — | Positive jog on the selected axis |
| — | held | Negative jog |
| held | held | Cancel (`0x85`) |
| — | — | Cancel (`0x85`) |

- **Feed:**
  - `PANEL_JOG_FEED` × the rapid selector (position 1 → 25 %, 2 → 50 %, 3 → 100 %; 4 or invalid → the last valid value, 100 % until there is one), clamped by `GetAxisMaxFeedX100()`. Decided by the owner 2026-12-30: jog speed follows the rapid selector, 100 % = 15000 mm/min (the default of `PANEL_JOG_FEED`);
  - with **Manual Rapid** (B4) held at the same time: the axis maximum rate (`$110+axis`) × the rapid selector (position 1 → 25 %, 2 → 50 %, 3 → 100 %; position 4 or invalid → the last valid value, 100 % until there is one). Decided 2026-12-06;
  - neither override selector changes jog speed: grblHAL doesn't apply overrides to jogs (F20).
- **Segment streaming** (F13), as implemented in M6:
  - one line in flight at a time: a new `$J=G91` segment (feed × `SEG_MS` = 60 ms long) is sent only after the previous `ok`, and only while the estimated travel still queued ahead is at most one segment. So at most 2 segments are queued;
  - the queue estimate grows when the `ok` arrives, not when the line is sent: a late `ok` can't let the queue grow;
  - on release, both buttons, link loss, mode or axis change, E-stop, alarm or an error, the panel sends `0x85`. A segment whose `ok` comes after the cancel is cancelled again (`0x85` once more);
  - **after a stop** no new motion starts until the controller has been out of JOG for 2 status reports. While it stays in JOG, `0x85` is sent again every 300 ms (after 2 reports), up to 20 times: a plain UART drops a corrupted byte, so one cancel can be lost. Starting meanwhile shows "Wait: axis moving";
  - a motion line is **never given up on**: without an answer for 2 s the panel stops (`0x85`) and keeps waiting for the answer. A line given up on could still execute later;
  - if every `0x85` is lost, the machine overruns by at most 2 segments.
- **Start:** a new press (not a button held across a mode change) after frame confirmation. The press latches; releasing it stops.
- Refused while an aux output may be on ("Aux output on: no jog"): grblHAL would refuse the M65 that switches it off while jogging (F17).
- **Preconditions:**
  - the axis exists (`axis < GetNumberOfAxis()`), else "Axis not available";
  - in control;
  - state IDLE or JOG;
  - command path open (gate 5).
- **Soft limits:** a jog past a soft limit is refused by grblHAL with error:15 unless the controller has `$40=1`, and that error closes the command path until Reset (F1). LIMITATIONS recommends `$40=1`; the panel never changes it.

### 4.4 MPG (4)

1. Wheel counts since the last frame (`panel_mpg_delta`). Discard them if implausible ([PROTOCOL.md](PROTOCOL.md) section 6.3).
2. Detents = counts / `PANEL_MPG_COUNTS_PER_DETENT` (default 4: ×4 decoding of the 100 PPR wheel). The remainder is kept.
3. Distance = detents × step from the Rapid/MPG step selector.
4. Sent as an incremental jog (`Jog()`) at the axis maximum rate (`$110+axis`; `PANEL_JOG_FEED` while that isn't known), so the machine follows the wheel. One line in flight at a time, and a new move only when the estimated travel queued ahead is at most `SEG_MS`. Detents that arrive meanwhile are added up and sent with the next move.
5. **Lag limit:** pending detents are cut to `MPG_LAG_MS` (200 ms) of travel at that feed; a faster wheel is dropped, not stored. The move time is rounded up, so the estimate never ends early.

Plausibility (step 1): a wheel difference larger than 4000 counts/s × (time since the last frame, at most 100 ms, + 20 ms) is discarded and counted (`GetMpgDiscarded()`).

Also:
- Jog + and Jog − do nothing in MPG mode.
- The rapid override is not changed in MPG mode: that position selects the step.
- Counts are dropped, not stored, while not in control, while the step is invalid, during gates 1-5, and at a mode or axis change. A move already queued is then cancelled (`0x85`), as for a jog.
- An MPG move ends by itself: everything answered, its estimated time over, and the controller out of JOG for 2 reports.

### 4.5 ZRN, reference return to machine zero (5)

- **Trigger:** press of Jog + or Jog −; the direction doesn't matter.
- **Preconditions:**
  - state IDLE;
  - in control;
  - command path open;
  - axis valid;
  - **axis homed**, from the `H:` mask (F4). Without a mask (`$22` bit 1 off), the all-homed flag is used.
  - While the homed state is unknown (no `H:` yet; also after a controller restart or 300 ms without a report), the panel asks for a full report (0x87), at most once a second, and refuses. Message: "Axis not referenced".
  - no motion settling after a stop, no line in flight, no aux output on.
  - Refusals: "ZRN: only when idle", "Axis not referenced", "Wait: axis moving", "Aux output on: no jog" (shown 2 s).
- **Command:** `JogInMachineCoodinates(axis, 0, feed)`, single axis only. The feed is `PANEL_ZRN_FEED` × the rapid selector, as the jog feed (section 4.3, owner 2026-12-30), clamped by `GetAxisMaxFeedX100()` because that call doesn't clamp it (F7). It is a jog, so soft limits apply, and jog cancel, Feed Hold and Reset stop it.
- **After the trigger is released:** the axis keeps moving to zero (one-shot). **DEFAULT — CONFIRM.** A new press of Jog + or Jog − (`0x85`), Feed Hold, Reset, E-stop, link loss or a mode or axis change stops it. The cancel is repeated while JOG stays (section 4.3): a single lost `0x85` would otherwise let it run to zero.

### 4.6 Home (6)

- **Trigger:** press of Jog + or Jog −.
- **Preconditions:**
  - state IDLE or ALARM;
  - `IsHomingEnabled()`;
  - single-axis homing allowed (`$22` bit 1, from `$$`);
  - axis valid;
  - in control;
  - command path open.
- Not with E-stop or a panel input fault active (ALARM is allowed: homing is how an alarm is cleared).
- **Command:** `$H<letter>`. grblHAL makes the final decision (F11); a refusal shows up through gate 5. The panel waits for the answer, which grblHAL sends when homing has finished; meanwhile nothing else is sent.
- **Without homing** (`$22` bit 0 off): "Homing disabled ($22)". **Without single-axis homing** (`$22` bit 1 off): "1-axis homing off $22". The panel **never** falls back to `$H` (all axes). Recorded in LIMITATIONS. The owner's `$22=3` has both bits.
- Other refusals: "Home: only idle/alarm", "Wait: axis moving" (shown 2 s).
- Reset stops homing.

### 4.7 One handwheel, on the panel (2026-12-10, all features 2026-12-12)

There is one handwheel, on the panel. The pendant's own encoder input (TIM2, PA15/PB3) is no longer read and its wheel can be left off the BOM (owner and Bharath K, 2026-12-10). Everything the pendant's wheel did, the panel wheel does now. **At any moment the wheel feeds one thing only.**

| Panel Mode selector | Pendant screen | The wheel |
|---|---|---|
| MPG | doesn't claim the wheel | jogs the panel's axis by the panel's step (section 4.4); status box `MPG X x1` |
| MPG | **claims** the wheel: jog screen with an axis picked, rotary table with Radius, Z or Arc length in focus | the panel's MPG stops; the clicks go to the screen, which moves as the pendant's own wheel did (feed from the wheel speed, the screen's step, lathe X reversed, speed-limit matching on the jog screen; Z jog, radius change and arc move on the rotary table); status box `MPG SCREEN` |
| any other valid mode (Cancel, Single Block, Jog, ZRN, Home) | any | the pendant's knob: values, menus, lists, value boxes, spindle speed on the jog screen, center X/Y on the rotary table. **Moves nothing.** |
| invalid, link not UP, panel disabled | any | nothing |

Hand-over rules (PanelCtrl):
- The clicks go to a claiming screen only in MPG mode, with the link UP, in control, no E-stop, input fault, alarm, error or aux output, state Idle or Jog, **and only after the panel's own MPG motion has finished and settled** (cancelled with `0x85`, out of JOG for 2 reports).
- When the screen stops getting the clicks (claim dropped: axis unpicked, focus moved, screen left; mode changed; link lost; E-stop; Feed Hold; state change), the panel sends a jog cancel (`0x85`, repeated while JOG stays) and its own MPG waits until the controller is out of JOG. So the screen's jog and the panel's MPG never overlap.
- A screen takes only the clicks turned while they were passed to it; clicks pending when they stop being passed are dropped.
- One click = one detent (`MPG counts/detent`, default 4). A part of a detent is kept while the wheel keeps its job and dropped when the job changes; at a new link (resync) the wheel count is the new base, so nothing jumps.

Without the panel a value box still works by touch: its **−** / **+** buttons step the value by the chosen scale (a list by one item), the same as one knob click.

Code: PanelCtrl counts knob detents (`GetKnobCount()`) and passed detents (`GetWheelMotionCount()`, `IsWheelPassed()`); the screen's claim comes in through `SetScreenClaim()`. PanelLink moves them between PanelCtrl and InputDrv (`ClaimWheel()`, `SetKnobCount()`, `SetWheelMotion()`); knob clicks reach the screens through the encoder callbacks, passed clicks only through `GetWheelMotion()` in the claiming screen's timer.

---

## 5. Buttons and switches in every mode

### 5.1 Cycle Start (B7), F5 — DEFAULT — CONFIRM (N2)

| Controller state | Cycle Start does |
|---|---|
| HOLD or TOOL | `Run()`: resume (realtime, works without control) |
| IDLE, Program Sender is the current screen | ProgramSender's own start path (its left-button handler, run in the Application task). No streaming logic is duplicated. |
| IDLE, any other screen | `Run()`, the same as the left button's fallback |
| RUN | `Run()`, harmless. Never `Hold()`. |

### 5.2 Optional Stop (B2) and Block Delete (B3), toggle switches

- The switch level is the target; the controller state is `Pn:` `T` (optional stop) and `L` (block delete).
- When they differ, send `0x88` (optional stop) or `$B` (block delete) once. The next try comes only after 300 ms **and** two new status reports (the first may have been requested before the byte arrived).
- After 3 tries without a change, stop and show "Opt stop: no feedback" / "Blk del: no feedback". A new switch position starts again.
- **Controller has the switch** (`T` or `L` in `[SIGNALS:]`, F8/F9): nothing is sent; show "Opt stop: ctrl switch" / "Blk del: ctrl switch".
- **`[SIGNALS:]` not known yet** (it comes with `$I`, which GrblComm asks for when the pendant takes control): nothing is sent; show "Switches: take control". Verified in M5: when the controller has the switch, grblHAL doesn't take the byte as a command and it lands in the line buffer, where it corrupts the next line (grblHAL `protocol.c:930-938`, `290-326`). Sending blind is not safe.
- `$B` is a line command: sent only in control, in IDLE, with the command path open and **no program streaming** (a line in between would make Program Sender's tracked command read as failed). grblHAL refuses `$B` during alarm or E-stop (`system.c:1172`). Otherwise "Blk del: take control".
- Optional Stop works without control (realtime byte, status polled while the link is UP).

### 5.3 Coolant (B9), toggle switch, flood

- **Acts on switch changes only** (changed in M5). Switched on: bring coolant on; switched off: bring it off. Then it stops following. So:
  - a program's own M8/M9 is not fought by the switch position;
  - coolant that a Reset, an alarm or M9 switched off doesn't come back on by itself;
  - the switch position found when the link comes UP is no change.
- `CoolantFloodToggle()` (`0xA0`) until `A:` shows the target; retries as section 5.2. After 3 toggles without a change: "Coolant: no feedback" (F14).
- grblHAL takes the toggle only in IDLE, RUN and HOLD (`protocol.c:762`); in other states the change waits.
- Switching **on** during gate 2 is dropped, not done later. Switching off always works.
- Works without control (realtime byte, gate 8).

### 5.4 Overrides

- **Feed (10-160 %) and spindle (50-125 %):**
  - compare the reported `Ov:` value with the target;
  - if they differ by 10 or more, send a coarse step, otherwise a fine step;
  - send **one step per new `Ov:` value** (F12), so it doesn't overshoot: the next step waits until the value changed, or two more `Ov:` reports came without a change (grblHAL sends `Ov:` at a change and on every 10th-20th report);
  - if neither happens within 1 s, stop and show "Override: no feedback"; a new target starts again;
  - nothing is sent before the first `Ov:` report.
- **Rapid** (not in MPG mode): position 1 → `0x97` (25 %), 2 → `0x96` (50 %), 3 → `0x95` (100 %), 4 → nothing. Sent only when the target differs from the reported value.
- **Invalid selector:** keep the last valid target, never jump.
- **The panel is the master** while the link is UP: an override changed on the touchscreen is turned back to the selector value. Documented in LIMITATIONS.
- Work in every mode and without control (gate 8, decided 2026-12-06).

### 5.5 Reset (B1) and Feed Hold (B8)

These are gates 3 and 4 (section 2). Both work in every mode, also without control: they are realtime bytes.

### 5.6 Manual Rapid (B4)

Only a modifier in Jog mode (section 4.3): jog at the axis maximum × the rapid selector. On its own it does nothing.

---

## 6. Aux outputs: Lube Inch (B11) and Tool Declamp (B10)

### 6.1 Common rules

- **Momentary:** press → `M64 P<port>`, release → `M65 P<port>`.
- Needs control, an open command path and gate 2 clear. They are G-code lines, so grblHAL refuses them in JOG, ALARM and E-stop states with error:9 (F17).
- **Port check** (decided 2026-12-06): `M64`/`M65` is sent only for a port below the number of free digital outputs the controller reports in `[AUX IO:]` (`$I`, the second number). While that is unknown the press is refused with "Aux port not reported", a port beyond it with "Aux port N not found": a wrong port would close the command path (F1).
- **M64** (on) only in IDLE, with no program running, no panel motion and no motion settling. The output is believed ON from the moment `M64` is sent.
- **M65** (off) needs control, an open command path, IDLE and no program running; it is retried every cycle until accepted.
- Presses latch like jog presses; a refusal is shown for 2 s.
- On link loss, E-stop, a mode change, or a condition dropping while held: `M65` at once.
- **grblHAL never switches an aux output off by itself, and doesn't report its state (F19).**
  - The panel remembers "output believed ON" and repeats `M65` until it is accepted.
  - Until then it shows "Aux output N may be ON", and Reset doesn't clear that message.
  - If the command path is closed (gate 5), `M65` can't be sent until Reset: "Aux N ON: press Reset".
  - While any output may be on, jog, MPG and ZRN are refused (section 4.3).

### 6.2 Lube Inch (B11)

- Port `PANEL_AUX_LUBE_PORT` (default 0; disabled: "Lube disabled").
- **IDLE only.** Changed by F17: grblHAL refuses M64 while jogging, so it can't run "in IDLE or JOG" as AGENT_PROMPT §6.11 says.
- Blocked while a program runs (RUN, HOLD, TOOL): a line would be put into the program stream. Refused: "Lube: only when idle".

### 6.3 Tool Declamp (B10): software spindle interlock (decided 2026-12-06, changed 2026-12-07 by Q8)

- Port `PANEL_AUX_DECLAMP_PORT`, default 1.
- **Declamp (output on)** only while all of these hold:
  - the button is held;
  - mode Jog;
  - state IDLE;
  - grblHAL reports the spindle off (`!IsSpindleRunning()`);
  - **measured speed** (grblHAL reports it as the third value of `FS:`, only with spindle feedback in the controller): the measured speed is 0. That confirms the stop; no wait;
  - **no measured speed** (e.g. the encoder goes to the drive only): the reported speed is the command, 0 at once after M5. Then the spindle must have been reported off for at least `PANEL_DECLAMP_DELAY_MS` (default 5000 ms, spin-down wait; 0 switches it off). Any sign of the spindle (on, rpm not 0), an UNKNOWN state, and the link coming UP restart the wait.
- If any condition drops while held: `M65 P<port>` at once.
- **Clamp (output off)** is always allowed and sent at once: on release, and in every case of section 6.1.
- Refused presses show "Declamp: Jog mode only", "Declamp: only idle", "Declamp: spindle on" or "Declamp: wait spindle"; a disabled port "Tool declamp disabled".
- **This is not a safety interlock.** It depends on the controller's report, the link and the firmware, and grblHAL never switches the output off by itself (F19). The owner counts the spindle drive with its encoder as the hardware side (Q8, 2026-12-07); a drive holds the commanded speed but doesn't keep the spindle from starting while the drawbar is released. LIMITATIONS says so.

---

## 7. New settings (M7, General tab, IDs 9-17, N3)

Rows 9-17 of Settings → General, in this order. They apply within a second (PanelLink reads them again every second), no reboot. PanelCtrl clamps a stored value to the range below.

| ID | Setting | Row name | Default | Range | Notes |
|---|---|---|---|---|---|
| 9 | `PANEL_ENABLE` | Operator panel | enabled | enabled / disabled | Disabled: the link is treated as LOST (motion cancelled, aux outputs off, no panel commands), without the "Panel link lost" message; the top line shows `PANEL OFF`. Enabled again: presses and wheel motion meanwhile are discarded, held buttons need a new press. |
| 10 | `PANEL_TIMEOUT_MS` | Panel timeout | 100 ms | 50-1000 ms | Link LOST after this long without a valid STATUS |
| 11 | `PANEL_JOG_FEED` | Panel jog feed | 15000 mm/min | 1-100000 | 100 % of the rapid selector; clamped to the axis maximum |
| 12 | `PANEL_ZRN_FEED` | Panel ZRN feed | 15000 mm/min | 1-100000 | 100 % of the rapid selector; clamped to the axis maximum (F7) |
| 13 | `PANEL_MPG_COUNTS_PER_DETENT` | MPG counts/detent | 4 | 1-16 | VERIFY on the real wheel (TEST_PLAN 5.9) |
| 14 | `PANEL_AUTO_CONTROL` | Panel takes control | disabled | enabled / disabled | §7 of AGENT_PROMPT: `GainControl()` once per link UP, when the mode isn't Mode Cancel, the pendant isn't in control and the state is known (the software command is a toggle, so never while in control) |
| 15 | `PANEL_AUX_LUBE_PORT` | Lube aux port | 0 | -1 (disabled) - 31 | |
| 16 | `PANEL_AUX_DECLAMP_PORT` | Declamp aux port | 1 | -1 (disabled) - 31 | Section 6.3 |
| 17 | `PANEL_DECLAMP_DELAY_MS` | Declamp spin-down | 5000 ms | 0-60000 ms | Spin-down wait without a measured speed, section 6.3 |

**Info tab** (Settings → Info, refreshed once a second), after the Transport row: Panel link, Panel buttons (B0 ... B18 left to right, 1 = active; B12-B18 are the pendant buttons P1-P7), Panel inputs (selector positions `A M F R S`, `?` invalid; TEST_PLAN section 2 Step B), Panel frames, Panel CRC errors, Panel frames lost, Panel link losses, MPG discarded.

**Status box top line** (AGENT_PROMPT 6.13): while the link is UP with real inputs, the mode, axis and MPG step from the confirmed selectors in green (`CANCEL`, `SGL BLOCK`, `JOG X`, `MPG Z x100`, `ZRN B`, `HOME ?`, `MODE ?`); otherwise the link state in yellow (`NO PANEL`, `PANEL LOST`, `PANEL SIM`, `PANEL FLT`, `PANEL VER?`, `PANEL OFF`). Messages (section 8) are on the bottom line.

IDs are permanent once released (CLAUDE.md NVM rules). One build (USB removed), so the rows always exist; the F10 note "only with `PANEL_LINK_ENABLED`" no longer applies.

---

## 8. Messages

Shown in place of the controller status on the status box bottom line (22 characters, `PanelCtrl::MSG_LEN`). One at a time, the first of this list that applies. The link state, or the mode while UP, is always shown on the top line (section 7).

| Message | When |
|---|---|
| Panel version mismatch | Frames arrive with another VER ([PROTOCOL.md](PROTOCOL.md) section 6.1) |
| Panel link lost | Gate 1 |
| Panel input fault | Gate 2 |
| E-stop active | Gate 2: B0 or `Pn:E` |
| Error N: press Reset | Gate 5 (F1) |
| Aux output N may be ON / Aux N ON: press Reset | Section 6.1, until `M65` is accepted |
| Mode selector invalid | Section 3 |
| Axis selector invalid / Axis not available | Section 3, motion modes |
| Take control (MPG btn) | Motion modes without control |
| Shown 2 s after a refused press (the newest replaces the older): Wait: axis moving / Aux output on: no jog / ZRN: only when idle / Axis not referenced / Home: only idle/alarm / Homing disabled ($22) / 1-axis homing off $22 / Lube disabled / Tool declamp disabled / Aux port not reported / Aux port N not found / Lube: only when idle / Declamp: only idle / Declamp: Jog mode only / Declamp: spindle on / Declamp: wait spindle | Sections 4 and 6 |
| Switches: take control | Section 5.2: `[SIGNALS:]` not known |
| Opt stop / Sgl block / Blk del: ctrl switch | F8, F9 |
| Opt stop / Sgl block / Blk del: no feedback | Section 5.2 |
| Blk del: take control | Section 5.2 |
| Coolant: no feedback | Section 5.3 |
| Override: no feedback | Section 5.4 |
| Panel restarted (WDG) | WDG_RESET flag |
