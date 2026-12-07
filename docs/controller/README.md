# Controller outputs (supplied by the owner)

Put the raw answers of your grblHAL controller here, unedited, one file each:

| File | Send this to the controller | What it is used for |
|---|---|---|
| `$I.txt` | `$I` | firmware build, `NEWOPT` options (axes, `OS`/`BD` physical switches, aux outputs), driver/board |
| `$$.txt` | `$$` | all settings: `$10` status report mask, `$22` homing flags (single-axis bit), `$110`+ max rates, axis count |
| `status.txt` | `?` (a few times, idle and while jogging if possible) | real status report fields: `Pn:`, `Ov:`, `H:`, `FS:`, `Ln:`, `A:` |

Optional but useful: `$#.txt` (`$#`, coordinate offsets and tool table) and `$PINS.txt` (`$PINS`, lists every pin and its function, including the aux outputs `M64`/`M65` drive).

How to capture: any serial terminal connected to the controller's USB or UART port at its baud rate (grblHAL default 115200). Copy the whole answer including the final `ok`. Do this with the machine idle; none of these commands move anything.

The agent never sends anything to the controller itself. If you want it to read these for you, give it the serial port in chat; it is then allowed to send only `$I`, `$$` and `?`.
