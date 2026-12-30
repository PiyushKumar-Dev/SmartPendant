# Panel link protocol (PanelMCU → SmartPendant)

Milestone M2, 2026-12-04. Protocol version (VER) 2, header revision 3.
- Revision 2 added the SIM flag (2026-12-06).
- VER 2 / revision 3 (2026-12-30) added the 7 pendant buttons P1-P7 (B12-B18). STATUS grew from 24 to 32 bytes, so a VER 1 panel and a VER 2 pendant refuse each other (section 6): flash PanelMCU 0.2 together with SmartPendant 0.046.6 and PendantHMI.

The code is in one shared header:
- `SmartPendant/Application/PanelProtocol.h`
- `PanelMCU/App/PanelProtocol.h`
- `PendantHMI/lib/PendantLogic/PanelProtocol.h`

The two copies must be identical; `tools/check_shared.sh` compares them. When this document and the header disagree, **the header is correct** and this document gets fixed, the same rule as for `FramedUart`.

Tests: `SmartPendant/Tests/host/panel_protocol.c`, run by `Tests/host/run.py`.

---

## 1. Physical link

| Item | Value |
|---|---|
| UART | 115200 baud, 8 data bits, no parity, 1 stop bit (`PANEL_PROTO_BAUD`) |
| Direction in use | Panel → pendant only. Panel TX → pendant PA12 (USART6_RX). |
| Other direction | Pendant PA11 (USART6_TX) → panel. Reserved for a future LED frame (type 0x81); nothing is sent yet. Wired only if the panel has a free RX pin ([PINMAP.md](PINMAP.md) section 2). |
| Levels | 3.3 V UART levels at both MCU pins. Cable, shield and any level conversion are part of the owner's hardware design. |
| Cable | Shielded (owner, 2026-12-04). Length and routing: open question. |

Pin map P5 ([PINMAP.md](PINMAP.md) section 4) carries the same frames over I2C instead: see section 8.

---

## 2. Frame

```
SOF   VER   TYPE  SEQ   LEN   PAYLOAD[LEN]   CRC lo  CRC hi
0xA5  0x02  1 B   1 B   1 B   LEN bytes      2 B, little-endian
```

| Offset | Field | Meaning |
|---|---|---|
| 0 | SOF | Always 0xA5 |
| 1 | VER | Protocol version, 0x02. Changes only for an incompatible change. |
| 2 | TYPE | Frame type (section 3) |
| 3 | SEQ | Sender's frame counter: +1 per frame of any type, wraps 255 → 0, starts at 0 after a panel reset |
| 4 | LEN | Payload length. Each type has exactly one allowed LEN. |
| 5 | PAYLOAD | LEN bytes, all fields little-endian |
| 5+LEN | CRC | CRC-16/CCITT-FALSE over VER..PAYLOAD (offsets 1 to 4+LEN) |

**CRC-16/CCITT-FALSE:** polynomial 0x1021, initial value 0xFFFF, no reflection, no final XOR. The check value for the ASCII text `123456789` is 0x29B1.

Sizes:
- Overhead: 7 bytes.
- STATUS frame: 39 bytes, 3.4 ms at 115200 baud (the UART link of pin map P1; P5 uses I2C).
- HELLO frame: 14 bytes.
- Buffer bound `PANEL_PROTO_MAX_FRAME`: 39 bytes (payload bound 32): STATUS now fills it exactly.

There are no packed structs. Every field is written and read byte by byte, so the C and C++ compilers and both endiannesses agree.

---

## 3. Frame types

| TYPE | Name | LEN | Direction | Sent |
|---|---|---|---|---|
| 0x01 | STATUS | 32 | panel → pendant | On any change, and at least every 20 ms (section 5) |
| 0x02 | HELLO | 7 | panel → pendant | At boot and every 1 s |
| 0x81 | LEDS | — | pendant → panel | **Reserved**, not defined. Receivers treat it as unknown. |

Types 0x01-0x7F go from panel to pendant; 0x80-0xFF go the other way.

Any other TYPE is unknown and rejected (section 6).

### 3.1 STATUS payload (32 bytes)

| Offset | Size | Field | Meaning |
|---|---|---|---|
| 0 | u24 | `buttons` | Bit n = input Bn active, after debouncing (table 3.2). Bits 19-23 are sent as 0 and ignored. |
| 3 | 19 × u8 | `press_cnt[0..18]` | Rising edges of Bn (inactive → active), wrapping 255 → 0 |
| 22 | u8 | `sel_axis` | Position 1-8, or 0xFF |
| 23 | u8 | `sel_mode` | Position 1-8, or 0xFF |
| 24 | u8 | `sel_feed` | Position 1-16, or 0xFF |
| 25 | u8 | `sel_rapid_step` | Position 1-4, or 0xFF |
| 26 | u8 | `sel_spindle` | Position 1-16, or 0xFF |
| 27 | i32 | `mpg_count` | Cumulative handwheel count (×4 quadrature), wrapping |
| 31 | u8 | `flags` | Bit 0 STARTUP, bit 1 INPUT_FAULT, bit 2 WDG_RESET, bit 3 SIM. Bits 4-7 are sent as 0 and ignored. |

**Selector positions.**
- Positions are 1-based physical positions.
- 0xFF means invalid: the Gray code was unstable or not in the panel's table.
- The decoder turns 0, and anything above the selector's position count, into 0xFF as well. The encoder never sends such a value.
- What each position means (X, Jog, 100 %, ...) is defined on the pendant side, in [MODES.md](MODES.md) section 3. Reserved positions are sent as positions, and the pendant treats them as invalid.

**Press counters** let the pendant see a press even when the frame that showed it was lost: a press is `panel_press_delta(new, old) > 0`. A toggle switch counts its on-edges too; the pendant uses its level.

**MPG count:** the pendant uses only differences, `panel_mpg_delta(new, old)`, which is wrap-safe.

**Flags:**

| Bit | Name | Set by the panel when | Pendant |
|---|---|---|---|
| 0 | STARTUP | Inputs are still settling after a reset (≥ 50 ms). While set, buttons and press counters are 0, selectors 0xFF, `mpg_count` 0. | Ignores the frame's content. Baselines (press counters, MPG) are taken from the first frame without STARTUP. |
| 1 | INPUT_FAULT | It found an input it can't trust. Example: a push button already active at power-on. M3 defines the full list in the PanelMCU docs. | Blocks all panel motion and aux outputs and shows "Panel input fault" |
| 2 | WDG_RESET | This run of the panel started with a watchdog reset | Shows a warning; nothing is blocked |
| 3 | SIM | The inputs come from the `PANEL_SIM` test pattern, not from the panel | Shows "PANEL SIMULATOR" permanently. The pattern presses jog and aux buttons: bench use only, never on a machine with motors. |

### 3.2 Input bits

| Bit | Input | Contact | Active when |
|---|---|---|---|
| 0 | B0 E-stop status | NC | Contact **open**: pressed, or wire broken |
| 1 | B1 Reset | NO push | Contact closed |
| 2 | B2 Optional Stop | NO toggle | Contact closed |
| 3 | B3 Block Delete | NO toggle | Contact closed |
| 4 | B4 Manual Rapid Traverse | NO push | Contact closed |
| 5 | B5 Jog + | NO push | Contact closed |
| 6 | B6 Jog − | NO push | Contact closed |
| 7 | B7 Cycle Start | NO push | Contact closed |
| 8 | B8 Feed Hold | NO push | Contact closed |
| 9 | B9 Coolant | NO toggle | Contact closed |
| 10 | B10 Tool Declamp | NO push | Contact closed |
| 11 | B11 Lubrication Inch | NO push | Contact closed |
| 12-18 | B12-B18 pendant buttons P1-P7 | NO push | Contact closed. The 7" pendant (PendantHMI) uses them as the seven 3.5" buttons (owner and sir, 2026-12-31; PINMAP 4.2), as button events from the press counters of the confirmed view; PanelCtrl acts on none of them, nor does the 3.5" pendant. Not wired in pin map P1 (always 0). |

The contact types come from the owner (2026-12-04): E-stop NC, all others NO. The panel converts pin levels to "active", so the bit always means "active" whatever the wiring.

### 3.3 HELLO payload (7 bytes)

| Offset | Size | Field | Meaning |
|---|---|---|---|
| 0 | u8 | `proto_rev` | `PANEL_PROTO_REVISION` of the sender. It counts compatible changes, such as a new flag bit. |
| 1 | u8 | `fw_major` | PanelMCU firmware version |
| 2 | u8 | `fw_minor` | |
| 3 | u8 | `fw_patch` | |
| 4 | u16 | `config_crc` | CRC-16 of the panel's pin map, Gray tables and timings. The pendant shows it, so anyone can see which configuration is flashed. |
| 6 | u8 | `reset_cause` | Bits: 0x01 power, 0x02 NRST pin, 0x04 IWDG, 0x08 WWDG, 0x10 software, 0x20 brown-out, 0x40 low-power |

---

## 4. Examples (also the test vectors)

STATUS, SEQ 0x10:
- Jog +, Feed Hold and P7 held.
- Press counters 0..18.
- Axis 1, mode 3, feed 10, rapid/step 2, spindle 11.
- MPG −2, no flags.

```
A5 02 01 10 20  20 01 04  00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F 10 11 12  01 03 0A 02 0B  FE FF FF FF  00  89 F8
```

HELLO, SEQ 0x00:
- Revision 1.
- Firmware 0.1.0.
- Config CRC 0x1234.
- Reset cause power + pin.

```
A5 02 02 00 07  01 00 01 00 34 12 03  09 33
```

`Tests/host/panel_protocol.c` builds both and compares byte for byte. The CRCs were computed with a separate Python implementation. It also feeds the VER 1 STATUS of the previous version (`A5 01 01 10 18 ... 54 BB`) and checks that it gives no frame, only `err_version`.

---

## 5. Sender rules (PanelMCU)

1. Send STATUS:
   - when any field differs from the last STATUS sent, but not sooner than **5 ms** after it (`PANEL_STATUS_MIN_INTERVAL_MS`);
   - and at the latest **20 ms** after it (`PANEL_STATUS_MAX_INTERVAL_MS`).
   - The line is then at most 68 % busy (UART, P1).
2. **Repeat each change once.** After a STATUS that differs from the previous one, send one more STATUS 5 ms later, even if nothing changed. The pendant confirms a change with that second frame (section 6.3) at a cost of about 5 ms.
3. HELLO at boot, before the first STATUS, and then every 1 s, so a pendant that starts later still learns the panel version.
4. SEQ +1 per frame, any type.
5. STARTUP is set from reset until the inputs have been stable for at least 50 ms; content as in section 3.1.
6. Never send a value outside its range. The encoder enforces this (`panel_status_encode`).

---

## 6. Receiver rules (SmartPendant)

### 6.1 Frame receiver

API in `PanelProtocol.h`. After every `panel_rx_put(byte)`, call `panel_rx_get(&frame)` until it returns false. Called that way, the 39-byte buffer never fills.

Checks, in this order, each as soon as its byte has arrived:

| Check | On failure |
|---|---|
| First byte is SOF | Skip to the next SOF (`bytes_skipped`) |
| VER = 2 | `err_version` |
| TYPE known | `err_header` |
| LEN = the TYPE's length | `err_header` |
| CRC | `err_crc` |

- **Resync:** on any failure the receiver drops only the first byte and rescans the bytes it already holds from the next SOF. A real frame that started inside a false candidate is still found.
- Rejected frames are dropped silently, apart from the counters.

Statistics, all `uint32_t` (CLAUDE.md invariant):
- `frames_ok`, `err_version`, `err_header`, `err_crc`, `bytes_skipped`, `overflow`;
- `seq_lost`: frames missing according to SEQ. A panel reset shows up as one gap.

Every byte ends up in exactly one place: a delivered frame, `bytes_skipped`, `overflow`, or the buffer. The test checks this.

A panel with another VER produces only `err_version` and no frames. PanelLink shows "Panel protocol mismatch" when `err_version` grows while `frames_ok` doesn't.

### 6.2 Link state (PanelLink, M4)

| State | Becomes | When |
|---|---|---|
| LOST (at start) | UP | 3 consecutive valid STATUS frames without STARTUP (consecutive SEQ, AGENT_PROMPT §6.0) |
| UP | LOST | No valid STATUS for `PANEL_TIMEOUT_MS`, default 100 ms (5 frame periods) |

On the way back to UP, the press counters and the MPG count are baselined from the new frames: presses and wheel motion during the outage are discarded.

### 6.3 How far to trust one frame

CRC-16 catches every error of 1 to 3 bits and every burst up to 16 bits in a frame this short. Randomly corrupted data that still has a valid header passes with a probability of about 1 in 65,536.

The test measures this: about 4 false frames out of 300,000 random candidates with valid headers. Random noise produced none in 4,000,000 bytes, because the header checks reject it first. That noise was weighted towards 0xA5, 0x01 and 0x18 to imitate frame starts.

So the pendant must not start anything on the word of a single frame:

| What | Rule |
|---|---|
| **Stopping actions**: Feed Hold, Reset, E-stop active, INPUT_FAULT, link LOST | Act on the first valid frame. A false stop is safe. |
| **Starting actions**: Cycle Start, Jog start, ZRN, Home, aux output on, toggles, override changes, mode or axis change | Act only when the next frame (SEQ + 1) shows the same value. The sender's repeat (section 5, rule 2) keeps the delay at about 5 ms. |
| **MPG** | A difference larger than the wheel can turn in the time since the last valid frame is discarded, and the count is re-baselined. The limit is set in M6; for example 10 turns per second, which is 4,000 counts/s at ×4 decoding of a 100 PPR wheel. |

---

## 7. Extending the protocol

- **New type:** pick an unused TYPE in the right direction range, give it one fixed LEN in `panel_payload_len()`, and add an encoder and decoder. Old receivers count it as `err_header` and ignore it.
- **New flag bit or new input bit:** a compatible change. Increase `PANEL_PROTO_REVISION`; old receivers ignore the bit.
- **Anything else:** for example a changed field layout, a changed LEN, or a changed meaning. Increase `PANEL_PROTO_VERSION`; the two ends then refuse each other visibly.
- Always edit both copies and run `tools/check_shared.sh` and `Tests/host/run.py`.

---

## 8. I2C transport (pin map P5)

The frames are the same as over UART (sections 2-5); only the way they travel changes.
- The panel is an I2C **target** at `PANEL_I2C_ADDRESS` (0x42, 7-bit).
- The ESP32 is the controller (master) and **reads**; it never writes. A write is accepted and ignored.

| Item | Value |
|---|---|
| Read | One read of `PANEL_I2C_BLOCK_SIZE` (41) bytes: `[LEN][frame, LEN bytes][zeros]` |
| LEN | 0 = no frame waiting; otherwise 1..39 (`PANEL_PROTO_MAX_FRAME`), the size of the whole frame from SYNC to CRC |
| Clock | Up to 400 kHz, set by the ESP32. A 41-byte read takes about 1 ms at 400 kHz and 4 ms at 100 kHz. |
| Queue | The panel keeps up to 4 frames (`I2CQ_SLOTS`). When it is full the oldest is dropped (counted; the panel LED stays on, as for a UART fault). |

**Panel rules**
1. A frame leaves the queue only when the ESP32 has read its LEN byte and every frame byte. A read cut short leaves the frame for the next read.
2. Each frame is served by one complete read. Frames come out in order and none is served twice after a complete read.
3. A read that holds the bus for 50 ms or more (`CFG_TX_TIMEOUT_MS`) resets the target. This is counted as a fault.

**ESP32 (reader) rules**
1. Read all 41 bytes every time. Pass the `LEN` frame bytes to `panel_rx_put()` only if the whole read succeeded and `LEN` ≤ 39. Otherwise drop the block.
2. Read again at once while `LEN` was not 0 (drain the queue), then poll about every 5 ms. The panel sends a frame at most every 5 ms (section 5), so a 5 ms poll keeps up.
   - Read slower than that and frames are dropped: the confirmation rule (section 6.3) needs consecutive sequence numbers, so starting actions are delayed. Stopping actions use the latest frame and are not.
3. Everything in section 6 applies unchanged: link timeout, sequence and the confirmation rule.
4. The ESP32 bus is shared with its touch controller. Take the bus mutex for the whole read.

Tests: `PanelMCU/Tests/host/panel_logic.c`, `QueueTests` and `QueueEndToEndTests`. They run the real link sender, the queue and a simulated reader that polls at random intervals and cuts reads short, through the real receiver. They check:
- no frame arrives twice or out of order;
- every frame arrives intact;
- no frame is older than the queue allows.
