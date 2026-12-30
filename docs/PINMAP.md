# Pin map: panel MCU and SmartPendant USART6

Milestone M2, 2026-12-04.

**Status:**
- Section 1 (SmartPendant): follows from the owner's decision (USB removed, PA11/PA12 = panel link).
- Section 2 (panel MCU): **PROPOSED — the hardware developer must confirm.** The panel BlackPill has fewer free pins than the panel needs (section 2.1); the owner must choose an option or send the panel's own pin assignment.

Pin numbers are for the UFQFPN48 package of the STM32F411CEU6 (both boards). Pin names, pin numbers and alternate functions are checked against ST's pin data for `STM32F411C(C-E)Ux`; it lists 36 I/O pins.

---

## 1. SmartPendant: USART6 on PA11/PA12

| Pin | No. | Was | Becomes | Setup |
|---|---|---|---|---|
| PA11 | 32 | USB_OTG_FS_DM (AF10) | **USART6_TX**, to the panel RX | AF8, push-pull. Idle high. Nothing is sent yet: reserved for the LED frame. |
| PA12 | 33 | USB_OTG_FS_DP (AF10) | **USART6_RX**, from the panel TX | AF8, **internal pull-up**, so an unplugged cable reads as idle, not noise |

**DMA.** In use today (`SmartPendant.ioc:5-52`): DMA2 Stream2 SPI1_TX, Stream3 SDIO, Stream5 USART1_RX, Stream7 USART1_TX.

| Request | Stream | Mode |
|---|---|---|
| USART6_RX | DMA2 **Stream1** channel 5 (free) | Circular, into the PanelLink ring buffer |
| USART6_TX | DMA2 **Stream6** channel 5 (free) | Reserved for the LED frame. M4 may leave TX without DMA until then. |

**USB.** USB is removed from the firmware (owner, 2026-12-04; [ANALYSIS.md](ANALYSIS.md) section 0).
- The USB-C connector of the pendant's BlackPill stays wired to PA11/PA12 on the board, so it must not be connected to a PC while the panel is connected.
- **Firmware update:**
  - SWD (ST-Link);
  - or the ROM bootloader on USART1 (PA9/PA10, the controller UART);
  - or USB DFU through the ROM bootloader, **with the panel cable unplugged**. The ROM bootloader doesn't depend on the application, so DFU still works (F16 corrected; bench test in TEST_PLAN).
- Details in BUILD_FLASH (M7).

**Handwheel.** The pendant's encoder input (TIM2 CH1/CH2 on PA15/PB3) is no longer read (2026-12-10, one handwheel: MODES.md section 4.7). Leave it unconnected; the pins stay configured as in `.ioc`.

**Wiring:**

| Panel | Pendant |
|---|---|
| TX (proposed PA9, section 2.2) | PA12 (USART6_RX) |
| RX (only with option P2, PA10) | PA11 (USART6_TX) |
| GND | GND |
| Shield | Per the owner's design (usually connected at one end) |

---

## 2. Panel MCU (STM32F411CEU6 BlackPill): PROPOSED — hardware developer must confirm

### 2.1 Not enough free pins

The panel needs **30 inputs**:
- 12 buttons and switches;
- 16 selector bits: axis 3, mode 3, feed 4, rapid/step 2, spindle 4;
- MPG A and B.

It also needs the UART TX, plus an RX if the pendant is ever to send LED states. That makes **31 or 32 pins**.

The board has 36 I/O pins. With everything AGENT_PROMPT §5.1 keeps free, only **27** are left:

| Kept free | Pins | Why |
|---|---|---|
| SWD | PA13, PA14 | Programming and debugging |
| Panel's own USB | PA11, PA12 | USB DFU of the panel (§5.1) |
| Status LED | PC13 | On-board LED to 3.3 V. Not usable as an input. |
| 25 MHz crystal | PH0, PH1 | System clock |
| 32.768 kHz crystal | PC14, PC15 | Fitted on the BlackPill |

Even the 27 include two pins with caveats:
- PA0 has the on-board KEY button to GND.
- PB2 is BOOT1. Some WeAct board versions fit a resistor to GND on it: **VERIFY on the actual board.**

AGENT_PROMPT D1 says "Enough GPIO; no shift registers / I2C expander". With the pins above kept free, that isn't true. **One of these options is needed:**

| Option | What changes | Gives up | Extra parts |
|---|---|---|---|
| **P1 (proposed)** | Uses PA11/PA12 and PC14/PC15 as inputs too. Exactly 31 pins: 30 inputs + TX. | Panel USB/DFU: flash the panel with SWD, which is on the BlackPill header. No pendant → panel RX, so no LED frame. The 32.768 kHz crystal should be removed (recommended; see the notes). | None |
| P2 | Selectors read as a diode matrix: 5 common lines driven one at a time, 4 shared data lines with pull-ups, one diode per contact. 16 selector pins become 9. 25 pins in total, including TX and RX. | Nothing from the table above. The selectors need a separate common terminal each: check the DPP03 datasheet. | 16 small diodes |
| P3 | A board with more pins and the same MCU family (for example an STM32F411 in LQFP64, such as NUCLEO-F411RE: 50 I/O) | BlackPill form factor | Another board |
| P4 | Shift registers or an I/O expander | Excluded by D1 | Expander |

**If the panel hardware is already designed** (the owner said voltages are handled in the design), its pin assignment is what counts. Please send it, or the schematic, and M3's `config.h` will follow it. The firmware keeps the pin map, the active levels and the Gray tables in one table, so a different map is a configuration change, not a code change.

### 2.2 Proposed map (option P1)

Unless stated otherwise:
- inputs use the internal pull-up (30-50 kΩ) with the contact to GND;
- the owner's design handles the voltages.

"Active" is what the STATUS frame reports ([PROTOCOL.md](PROTOCOL.md) section 3.2).

**Fixed functions**

| Pin | No. | Function | Notes |
|---|---|---|---|
| PA9 | 30 | USART1_TX (AF7) → pendant PA12 | Push-pull. USART1 is also a ROM-bootloader port. |
| PB6 | 42 | TIM4_CH1 (AF2), MPG A | Timer encoder mode, ×4: 400 counts per turn for 100 PPR. Input filter on. PB6/PB7 are 5 V-tolerant (FT) I/O; check against the F411 datasheet pin table if the wheel's 5 V outputs reach the MCU directly. |
| PB7 | 43 | TIM4_CH2 (AF2), MPG B | As PB6 |
| PC13 | 2 | Status LED (on board, active low) | Output only |
| PA13, PA14 | 34, 37 | SWD | Kept free |
| PH0, PH1 | 5, 6 | 25 MHz crystal (WeAct F411; VERIFY on the board) | |

**Buttons and switches**

| Input | Pin | No. | Contact | Pin level when active | Why this pin |
|---|---|---|---|---|---|
| B0 E-stop status | PB12 | 25 | NC | **High** (contact open, or wire broken) | Clean pin. Fail-safe: a broken wire reads as E-stop. |
| B1 Reset | PA0 | 10 | NO | Low | Shares the on-board KEY button: pressing KEY is a Reset, the safe direction |
| B2 Optional Stop | PA12 | 33 | NO toggle | Low | Panel USB D+. A USB cable plugged in (15 kΩ pull-down in the PC) can turn Optional Stop on, the safe direction. |
| B3 Block Delete | PB8 | 45 | NO toggle | Low | Clean pin: a false Block Delete would change what a program does |
| B4 Manual Rapid | PA10 | 31 | NO | Low | Clean pin |
| B5 Jog + | PB15 | 28 | NO | Low | Clean pin |
| B6 Jog − | PA8 | 29 | NO | Low | Clean pin |
| B7 Cycle Start | PB14 | 27 | NO | Low | Clean pin |
| B8 Feed Hold | PB13 | 26 | NO | Low | Clean pin |
| B9 Coolant | PA11 | 32 | NO toggle | Low | Panel USB D−. A plugged USB cable could turn coolant on: a nuisance, not a hazard. |
| B10 Tool Declamp | PB9 | 46 | NO | Low | Clean pin |
| B11 Lubrication Inch | PB2 | 20 | NO | Low | BOOT1. If the board has a resistor to GND here, the button reads as held: the panel then sets INPUT_FAULT at power-on (push button active at start), which blocks panel motion. Found at commissioning. |

**Selectors** (bit 0 = least significant bit of the switch's code)

| Selector | Bit 0 | Bit 1 | Bit 2 | Bit 3 |
|---|---|---|---|---|
| Axis (8 positions, 3 bits) | PA1 (11) | PA2 (12) | PA3 (13) | — |
| Mode (8 positions, 3 bits) | PA4 (14) | PA5 (15) | PA6 (16) | — |
| Feed override (16 positions, 4 bits) | PA7 (17) | PB0 (18) | PB1 (19) | PB10 (21) |
| Rapid / MPG step (4 positions, 2 bits) | PC14 (3) | PC15 (4) | — | — |
| Spindle override (16 positions, 4 bits) | PA15 (38) | PB3 (39) | PB4 (40) | PB5 (41) |

Selector contacts are assumed to close to GND (active low), with one common per switch. The Gray-code-to-position table of each selector is a configuration table in M3. It must be checked against the real switches at commissioning (AGENT_PROMPT §4): **please send the code table of each switch part** (DPP03 007N20R, 015J20R, 003N20R).

### 2.3 Notes on the pins with caveats (P1)

- **PC14/PC15** are the 32.768 kHz crystal pins.
  - They work as plain inputs while the LSE oscillator is off, which it is: the panel has no RTC.
  - The crystal stays between them and couples a short spike from one to the other when a contact changes. Both are bits of the same 2-bit selector, which is unstable during a change anyway and is filtered by the 3-sample stability check.
  - Removing the crystal is still recommended.
  - They are backup-domain pins: low speed, and only inputs are used here.
- **PA15, PB3, PB4** are JTAG pins at reset (JTDI, JTDO/SWO, NJTRST). The firmware makes them GPIO; SWD on PA13/PA14 still works, but SWO trace is lost.
- **PA11/PA12, panel USB:** under P1 the panel can't be flashed over its USB-C. Use SWD. Don't plug a USB cable into the panel BlackPill while it is in the panel.
- **PA0, KEY:** pressing KEY is a Reset, which stops the machine; harmless.
- **PB2, BOOT1:** only read at reset when BOOT0 is high, so it doesn't affect a normal boot. A contact to GND is the default BOOT1 = 0 anyway.
- **Push buttons active at power-on** (stuck, shorted or pulled low) set INPUT_FAULT. That covers PA0 (Reset), PB2 (Lube) and every other push button. Toggle switches can legitimately be on at power-on, so a stuck toggle can't be detected. That is why the toggles on caveat pins (B2 Optional Stop, B9 Coolant) were chosen so that "stuck on" is harmless.

### 2.4 Option P2 in short (if chosen)

- The 5 selectors become a 5 × 4 matrix:
  - 5 common lines driven low one at a time (open-drain outputs);
  - 4 data lines with pull-ups;
  - one diode per contact (anode at the data line), so a closed contact on one selector doesn't feed into the others.
- One phase per 1 ms scan gives each selector a fresh reading every 5 ms. That is fast enough for a 3-sample stability check (15 ms).
- Pins: 12 buttons + 9 matrix + 2 MPG + TX PA9 + RX PA10 = 25 of the 27.
- PA11/PA12 (panel USB DFU) and PC14/PC15 stay free, and the pendant → panel direction is wired.
- A full P2 pin table follows if the owner chooses it.

---

## 3. Questions for the hardware developer

1. Option P1, P2 or P3, or send your existing panel pin assignment or schematic.
2. BlackPill version. Is a resistor fitted on PB2 (BOOT1)? Crystal frequency (25 MHz assumed)?
3. Gray code table of each selector part (DPP03 007N20R, 015J20R, 003N20R), and the contact common: GND assumed.
4. Panel link cable: length, and whether it runs next to motor or spindle (VFD) cables.
5. How the MPG's 5 V A/B outputs reach the MCU: divider, buffer, or direct to FT pins.

---

## 4. Option P5: MCP23017 expander and I2C link to the ESP32 HMI — PROPOSED, confirm at bring-up

For the ESP32 7" HMI (CrowPanel DIS08070H). In sir's block diagram, 2026-12-23, the ESP32 talks to the BlackPill over I2C and the BlackPill reads an MCP23017.
- Build: `-DPANEL_PINMAP_P5=ON` (`tools/pm_build.sh Release build-p5 -DPANEL_PINMAP_P5=ON`). The default build is still P1 with the UART link.
- The UART link (PA9) is not used under P5.

### 4.1 What moved where

- **All 12 buttons stay on BlackPill pins.** E-stop, Reset and Feed Hold therefore don't depend on the expander or its bus.
- **The MCP23017 carries four selectors:** Axis, Mode, Feed override and Spindle override, 14 bits in all.
- **Rapid / MPG step stays on BlackPill pins** (PA5/PA6).
- **MCP23017 GPA7 and GPB7 are not used.** Since datasheet revision D (DS20001952) they are outputs only. The firmware drives them low; leave them unconnected.
- **If the expander can't be read** (missing, bus error, or it was reset and lost its setup):
  - the four selectors read invalid (`PANEL_SEL_INVALID`) at the next sample;
  - the panel sets INPUT_FAULT, so the pendant blocks panel motion;
  - Reset, Feed Hold and the overrides still work (MODES.md, row 2).
  - The panel configures the expander again every 100 ms.
  - Once it reads again, each selector is valid only after its usual 3 equal samples.
- **Checks on the expander's setup:**
  - Every read also checks the pull-up registers, which a chip reset clears.
  - The whole setup is read back and compared every 100 ms.

### 4.2 Pins

**Fixed functions**

| Pin | No. | Function | Notes |
|---|---|---|---|
| PB8 | 45 | I2C1_SCL (AF4) → MCP23017 SCL (pin 12) | 100 kHz, master. 4.7 kΩ pull-up to 3.3 V on the panel board. |
| PB9 | 46 | I2C1_SDA (AF4) → MCP23017 SDA (pin 13) | As PB8 |
| PB10 | 21 | I2C2_SCL (AF4) ← ESP32 IO20 (I2C SCL) | Target, address 0x42. The ESP32 clocks the bus; its board has the pull-ups (shared with the touch controller). |
| PB3 | 39 | I2C2_SDA (AF9) ↔ ESP32 IO19 (I2C SDA) | As PB10. PB3 is JTDO/SWO at reset; SWD still works. |
| PB6, PB7 | 42, 43 | TIM4 encoder, MPG A/B | As P1 |
| PC13 | 2 | Status LED | As P1 |
| PA13, PA14 | 34, 37 | SWD | Kept free |
| GND | | Common ground BlackPill ↔ ESP32 board ↔ MCP23017 | Required |

All four I2C pins are 5 V-tolerant (FT, DS10314 table 9). The links stay at 3.3 V.

**MCP23017** (address 0x20: A0, A1 and A2 to GND)
- VDD 3.3 V. RESET (pin 18) to 3.3 V through 10 kΩ, or directly.
- INTA/INTB unconnected; the panel polls every 5 ms.
- Contacts to GND; the internal 100 kΩ pull-ups are on.

**Buttons** (all on the BlackPill, internal pull-up, contact to GND; E-stop NC as in P1)

| Input | Pin | No. | Note |
|---|---|---|---|
| B0 E-stop status | PB12 | 25 | NC; high = active, as P1 |
| B1 Reset | PA0 | 10 | KEY button, as P1 |
| B2 Optional Stop | PA1 | 11 | |
| B3 Block Delete | PA2 | 12 | |
| B4 Manual Rapid | PA10 | 31 | |
| B5 Jog + | PB15 | 28 | |
| B6 Jog − | PA8 | 29 | |
| B7 Cycle Start | PB14 | 27 | |
| B8 Feed Hold | PB13 | 26 | |
| B9 Coolant | PA3 | 13 | |
| B10 Tool Declamp | PA4 | 14 | |
| B11 Lubrication Inch | PB2 | 20 | BOOT1, as P1 |
| B12 Pendant button P1 | PA7 | 17 | Protocol VER 2 (2026-12-30). 7" pendant: Face Left (left soft button) |
| B13 Pendant button P2 | PB0 | 18 | Face Right (right soft button) |
| B14 Pendant button P3 | PB1 | 19 | Side Left Up (previous page) |
| B15 Pendant button P4 | PA15 | 38 | Side Left Down (previous tab). JTDI at reset; the firmware makes it GPIO, SWD still works |
| B16 Pendant button P5 | PB4 | 40 | Side Right Up (next page). NJTRST at reset, as PA15 |
| B17 Pendant button P6 | PB5 | 41 | Side Right Down (next tab) |
| B18 Pendant button P7 | PA9 | 30 | USR (MPG button: take/release control). The UART TX of P1, free under P5 |

P1-P7 are NO push buttons to GND like B1-B11: one held at power-on is reported as INPUT_FAULT until released. On the 7" pendant they are the seven buttons of the 3.5" pendant (owner and sir, 2026-12-31; jobs in the table, details in PendantHMI README "Screens port"). In pin map P1 they aren't wired (no free pins) and always read inactive.

**Selectors** (bit 0 = least significant bit of the switch's code; contacts to GND, one common per switch)

| Selector | Bit 0 | Bit 1 | Bit 2 | Bit 3 |
|---|---|---|---|---|
| Axis (3 bits) | GPA0 (21) | GPA1 (22) | GPA2 (23) | — |
| Mode (3 bits) | GPB0 (1) | GPB1 (2) | GPB2 (3) | — |
| Feed override (4 bits) | GPA3 (24) | GPA4 (25) | GPA5 (26) | GPA6 (27) |
| Rapid / MPG step (2 bits) | PA5 (15) | PA6 (16) | — | — |
| Spindle override (4 bits) | GPB3 (4) | GPB4 (5) | GPB5 (6) | GPB6 (7) |

The numbers in brackets are MCP23017 pins (SPDIP/SOIC) or BlackPill MCU pins.

**Free under P5:**
- PA11/PA12: the panel USB, so DFU works again.
- PC14/PC15.

### 4.3 To confirm at bring-up

1. **I2C scan on the ESP32 bus** (IO19/IO20) with the panel connected. Expected: 0x42 (panel), the touch controller (GT911, 0x5D or 0x14) and the board's own devices (0x18 seen on V3.0 boards).
   - If 0x42 is taken, change `PANEL_I2C_ADDRESS` in `PanelProtocol.h` (both copies).
2. **I2C scan on the panel bus.** Expected: 0x20 (MCP23017) only.
3. **Wire length:** keep the BlackPill ↔ ESP32 wires short (I2C is a board-level bus; under about 30 cm), and keep them away from motor and VFD cables.
4. The Gray code table of each selector part, as for P1 (section 3, question 3).
