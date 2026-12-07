# Bench and machine commissioning tests

Status: section 2 (selector test chart) written 2026-12-07 at the owner's request. The other sections come in milestone M7 (AGENT_PROMPT.md section 9).

Nothing in this document is done by the software developer: every step is done by the owner, on the bench or on the machine.

---

## 1. Before you start

- The panel firmware (PanelMCU) is flashed and the panel is wired to the pendant.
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
5. Axis and Mode: the pendant will show the position read for every selector on a "Panel inputs" line (added in milestone M7). Write what it shows in the "Pendant shows" column.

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

