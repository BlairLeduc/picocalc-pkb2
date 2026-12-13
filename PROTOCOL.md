# Southbridge protocol

I²C slave address `0x1F`. Select a register with a one-byte frame, then read the reply. To write a value, send a two-byte frame with bit `0x80` set in the register number and the value in the second byte. A nonempty frame of the wrong length returns `[0x00, 0x00]` and has no side effects. Use a timeout on the host.

Multi-byte replies are fixed length. Read the whole reply. A new select replaces the prepared reply. FIFO reads dequeue when selected, so a short or abandoned read can lose events.

## Registers

| Reg | Name | Reply | Write |
|---|---|---|---|
| `0x01` | VER | `[0x00, 0x20]` | ignored |
| `0x02` | CFG | `[0x00, cfg]` | replaces `cfg` |
| `0x03` | INT | `[0x00, 0x00]` | ignored |
| `0x04` | KEY | `[count \| flags, 0x00]` | ignored |
| `0x05` | BKL | `[0x05, lcd]` | LCD backlight, then quantised |
| `0x06` | DEB | `[0x00, 0x00]` | ignored |
| `0x07` | FRQ | `[0x00, 0x00]` | ignored |
| `0x08` | RST | `[0x00, 0x00]` | schedules a reset |
| `0x09` | FIF | `[state, key]`. Selecting it dequeues one event | ignored |
| `0x0A` | BK2 | `[0x0A, kbd]` | keyboard backlight, then quantised |
| `0x0B` | BAT | `[0x0B, packed]` | ignored |
| `0x0C` | C64_MTX | 10 bytes | ignored |
| `0x0D` | C64_JS | `[0x0D, 0xFF]` | ignored |
| `0x0E` | OFF | `[0x0E, 0x01]` | power off after N seconds |
| `0x10` | MTX | 11 bytes | ignored |
| `0x11` | EVT | 17 bytes. Selecting it dequeues up to eight events | ignored |
| `0x12` | SIG | `PKB2` | ignored |

Anything else replies `[0x00, 0x00]`.

`0x12` is how a host tells this firmware from the stock image. Read it before writing `0x02`.

### CFG (`0x02`)

| Bit | Name | Power-on | Effect |
|---|---|---|---|
| 0 | `CFG_OVERFLOW_ON` | 0 | when set, a full FIFO keeps the newest event |
| 1 | `CFG_OVERFLOW_INT` | 1 | stored only; no interrupt pin |
| 2 | `CFG_CAPSLOCK_INT` | 0 | stored only |
| 3 | `CFG_NUMLOCK_INT` | 0 | stored only |
| 4 | `CFG_KEY_INT` | 1 | stored only |
| 5 | `CFG_PANIC_INT` | 0 | stored only |
| 6 | `CFG_REPORT_MODS` | 1 | Alt, Ctrl and the two Shifts are events |
| 7 | `CFG_USE_MODS` | 1 | Shift, Alt and Caps Lock rewrite keycodes |

Power-on value is `0xD2`. A write replaces the whole byte.

Raw mode for new software is `0x40`. It reports modifiers and unshifted keycodes. Drain `0x11` until it reports an empty batch to discard pending FIFO events at startup. A game or emulator can poll `0x10` for physical state in either cooked or raw mode.

### KEY (`0x04`)

Byte 0, bits 0–4: events waiting in the FIFO, 0–31. Bit 5: Caps Lock is on. Bit 6: always 0. Num Lock is not implemented.

### FIFO events

State is 1 pressed, 2 held, 3 released. An empty `0x09` read is `[0, 0]` and does not remove anything.

`0x11` is always 17 bytes: a count 0–8, then eight `(state, key)` pairs. Pairs past the count are zero. `0x09` and `0x11` share one 31-event FIFO. With `CFG_OVERFLOW_ON` clear, a new event past 31 is dropped. With it set, the oldest event is dropped.

The scan is every 16 ms. A key down for 300 ms then repeats every 100 ms, rounded to the next scan. Repeats of codes 32–127, Enter, Tab and Backspace are state 1. In cooked mode, unshifted arrow codes and Delete also repeat as state 1. Other repeats, including modifiers, Page Up and Page Down, are state 2.

Modifier codes, when `CFG_REPORT_MODS` is set: Alt `0xA1`, left Shift `0xA2`, right Shift `0xA3`, Ctrl `0xA5`. Symbol `0xA4` is never sent. The power button sends `0x91` pressed, and no release, from the PMU.

### Cooked translation

Translation occurs on the press while `CFG_USE_MODS` is set. The resulting code is reused for every repeat and release of that key. A configuration write affects subsequent presses.

- Shift plus a non-letter uses that key's alternate. `1` becomes `!`, Up becomes Page Up (`0xD6`), Down becomes Page Down (`0xD7`), Esc becomes Break (`0xD0`), Tab becomes Home, Del becomes End, Enter becomes Insert. An alternate of zero reports the base key: Left, Right, Space, Backspace.
- Shift plus a letter stays the capital.
- Caps Lock toggles on its own press (`0xC1`) and holds letters as capitals. The Caps Lock bit in `0x04` follows the toggle.
- Alt plus a letter reports the capital. Alt+`I` reports Insert, unless Caps Lock is already on, in which case the capital wins, matching the stock `if / else` chain.
- Alt+`,` and Alt+`.` step the LCD backlight. Alt+Space steps the keyboard backlight. Alt+`B` flashes the battery lamp. These shortcuts are recognized on press and act once on release of the corresponding key. They consume its FIFO events. In raw mode they are ordinary keys, and the host writes `0x05` and `0x0A` itself.
- Ctrl does not change the keycode.
- With Shift and Caps Lock both off, letters are reported in lower case.

Raw mode (`CFG_USE_MODS` clear) reports the cell's base code. Letters are `A`–`Z`. The host applies case.

Side buttons are scanned after the 7×8 matrix. In one 16 ms window, a matrix key is translated before a Shift press in that same window has taken effect. The arrow keys are side buttons and are scanned after both Shift keys, so Shift+arrow in one window is shifted. `0x10` does not depend on this order.

### MTX (`0x10`)

Eleven bytes, active low in the matrix and the arrow byte, active high in the modifier byte. This is the state at the end of the last scan.

| Offset | Contents |
|---|---|
| 0 | `0x10` |
| 1–8 | columns 0–7. Bits 0–6 are rows 0–6. Bit 7 is side button 0–7 of that column: Alt, Ctrl, left Shift, right Shift, `0`, `9`, `]`, `[` |
| 9 | arrows, bits 0–3: Right, Up, Down, Left. Bits 4–7 read as 1 |
| 10 | bit 0 left Shift, bit 1 right Shift, bit 2 Ctrl, bit 3 Alt, bit 4 Caps Lock |

A pressed key is a 0 in bytes 1–9 and a 1 in byte 10. Before the first scan, bytes 1–9 are `0xFF` and byte 10 is 0.

`0x0C` is the stock ten-byte view: `0x0C`, the same eight column bytes, then `0xFF`. It has no arrows and no modifier summary. `0x0D` is fixed at `[0x0D, 0xFF]`.

Base codes, one row per line. In bytes 1–8, bit *r* of byte 1+*c* is the key at row *r*, column *c* of this table:

```
F5  F4  F3  F2  F1  `  3  2
BS  Del Cps Tab Esc 4  E  W
P   =   -   \   /   R  S  1
Ent 8   7   6   5   F  X  Q
.   I   U   Y   T   V  ;  A
L   K   J   H   G   C  '  Z
O   ,   M   N   B   D  Sp (none)
```

Side buttons, in bit order: Alt, Ctrl, Shift left, Shift right, `0`, `9`, `]`, `[`, Right, Up, Down, Left.

### Backlight, battery, power, reset

LCD backlight values are multiples of 16, clamped to 16–240. Keyboard backlight values are multiples of 32 from 0 to 224. The next Alt+Space step after 224 wraps to 0 (off). Power-on LCD level is 32. Keyboard backlight is off. A write is quantised before the readback, so the reply is the value that will be applied. The main loop applies the PWM update.

Battery byte: bits 0–6 are percent. On the 20 s poll, bit 7 is set while the gauge says the pack is charging. The battery-insert and charge-start / charge-done interrupts set bit 7 whenever the percent is non-negative, which is what the stock firmware did.

`0x0E` reads `[0x0E, 0x01]`, meaning power-off is implemented. A write schedules PMU shutdown after N seconds. N below 6 is raised to 6, and another write replaces the pending deadline. Keyboard scanning and PMU polling continue during the countdown. The stock PMU thresholds are 5% for warning and 1% for shutdown. The stock software also requests shutdown at a 0% reading if its counter has reached four. The counter includes readings from 0–20% during startup, battery polls and charge events.

A read of `0x08` schedules an MCU reset one second later. A write schedules it after `value` seconds. A value of zero gives the host 20 ms to read the reply. The reply is `[0x00, 0x00]` in both cases, and the reset waits for I²C1 to go idle.

## Key codes

These match the stock header, including `F10` at `0x90`.

| Code | Key |
|---|---|
| `0x08` | Backspace |
| `0x09` | Tab |
| `0x0A` | Enter |
| `0x20`–`0x7E` | the cooked or raw character |
| `0x81`–`0x89` | F1–F9 |
| `0x90` | F10 |
| `0x91` | power button |
| `0xA1` | Alt |
| `0xA2` | Shift left |
| `0xA3` | Shift right |
| `0xA5` | Ctrl |
| `0xB1` | Esc |
| `0xB4` | Left |
| `0xB5` | Up |
| `0xB6` | Down |
| `0xB7` | Right |
| `0xC1` | Caps Lock |
| `0xD0` | Break |
| `0xD1` | Insert |
| `0xD2` | Home |
| `0xD4` | Del |
| `0xD5` | End |
| `0xD6` | Page Up |
| `0xD7` | Page Down |
