# PicoCalc keyboard firmware

Replacement firmware for the PicoCalc southbridge, the STM32F103R8T6 that owns the key matrix, both backlights, the battery gauge and the power rail. The I²C address stays `0x1F` and cooked input remains the default for existing programs. A host can read the full physical bitmap without changing modes.

The v1.0.0 firmware was tested on PicoCalc with both the Plus 2 W and the Plus 2. The release includes the STM32 binary and its SHA-256 checksum. [GitHub releases](https://github.com/BlairLeduc/picocalc-pkb2/releases)

The STM32 also controls power to the PicoCalc. Before flashing, [save and verify a recovery image](#capture-the-stock-baseline-and-save-a-recovery-image) of the installed firmware.

## What changes for a host

Cooked keys are still the power-on behaviour. Shift+1 produces `!`, Shift+Up produces Page Up, and letters follow Shift and Caps Lock. Alt+`,` and Alt+`.` adjust the display backlight, Alt+Space steps the keyboard backlight, and Alt+B flashes the battery status light.

The stock firmware had a Shift alternate of zero for Left, Right, Space and Backspace, and a zero alternate meant no event at all, including the release. Those four chords now report the base key. Shift+Up and Shift+Down stay Page Up and Page Down until a host asks for raw keys. A held key keeps its press code through repeats and release, even when Shift or Alt changes.

To enable raw key events, write `0x40` (`CFG_REPORT_MODS` only) to configuration register `0x02` by sending `[0x82, 0x40]`. Read the events from FIFO register `0x09` or `0x11`. In raw mode, letters stay `A`–`Z`, Shift+Up stays Up, and modifiers have their own events (`0xA1` Alt, `0xA2` left Shift, `0xA3` right Shift, `0xA5` Ctrl). Alt+comma, Alt+period, Alt+Space and Alt+B are passed to the host as key events. The host applies Shift, Ctrl and Caps Lock.

Detect this firmware before writing that byte. Register `0x12` returns the four bytes `PKB2`. The stock image does not, and its version register answers `[0x00, …]`. This image keeps that first version byte at `0x00`, so a reader that only looks at it still sees 0.0. The second version byte is `0x20`.

Two reads are there for programs that should not reconstruct state from the event stream:

| Register | Read | Use |
|---|---|---|
| `0x10` | 11 bytes | Every key, arrows included, as a bitmap |
| `0x11` | 17 bytes | Up to eight FIFO events in one transaction |
| `0x09` | 2 bytes | One FIFO event, as before |

`0x10` is the view to use for chords. The event stream still scans the main matrix before the side buttons, so a Shift that lands in the same 16 ms window as a letter does not apply to that letter. Shift is scanned before the arrow buttons, so Shift+Left in one window does apply. The bitmap is the physical state at the end of the scan and does not have that ordering.

Drain `0x11` until it returns an empty batch at startup. The FIFO still outlives the program that filled it, and one batch only holds eight events.

A full map of every register, the bitmap bits, and the cooked translation rules is in [PROTOCOL.md](PROTOCOL.md).

## What was dropped

This build omits the stock Alt+left Shift Num Lock and Alt+right Shift Caps Lock shortcuts. The Caps Lock key still toggles Caps Lock. The Symbol modifier and keyboard interrupt pin have no active mapping. Register `0x0D` (the C64 joystick) always reads "nothing pressed". The stock code clears its value on every main-loop pass. Register `0x0C` returns the 7×8 matrix plus the eight non-arrow side buttons, active low. The arrows are in `0x10` and the FIFO.

`0x03`, `0x06` and `0x07` still read as `[0, 0]`. Silence on the bus no longer reinitialises the slave after 2.5 s. A reset requested on `0x08` is scheduled and runs after the I²C transaction, instead of inside it.

The repeat targets are 300 ms to the first repeat and 100 ms between repeats, rounded to the next scan. Printable keys, Enter, Tab and Backspace repeat as extra presses. Cooked arrow and Delete events also repeat as presses, matching the stock capture. Modifiers and other navigation codes repeat as holds. The stock code can emit a second repeat on the next scan after the first, because its repeat timer starts at zero.

Up to the whole matrix can be down together. The stock tracker kept ten keys.

## Build the host tests

The keymap, the FIFO and the register protocol are plain C. From this directory:

```sh
make test
```

That compiles the portable core with warnings as errors and runs the checks under AddressSanitizer and UndefinedBehaviorSanitizer.

## Build the STM32 image

Install `arduino-cli` and run these targets from the repository root:

```sh
make firmware-toolchain
make firmware
```

The setup target installs STM32duino 2.10.0 and the pinned PicoCalc XPowersLib revision in `build/arduino`. The compile target uses Generic STM32F1 series, part Generic F103R8Tx, with the STM32CubeProgrammer Serial upload setting. It writes `build/firmware/picocalc_keyboard.ino.bin`.

## Capture the stock baseline and save a recovery image

Use the [Pico-side diagnostic](diagnostic/README.md) to record FIFO events and board status before replacing the southbridge firmware. It runs on the Pico and uses the stock 10 kHz bus speed.

DIP 1 on the back of the mainboard selects the STM32 bootloader. With DIP 1 on and the mainboard USB cable connected, read back the installed image twice:

```sh
stm32flash -r picocalc-keyboard-stock.bin -S 0x08000000:65536 /dev/tty.usbserial-XXXX
stm32flash -r picocalc-keyboard-stock-check.bin -S 0x08000000:65536 /dev/tty.usbserial-XXXX
cmp picocalc-keyboard-stock.bin picocalc-keyboard-stock-check.bin
```

Use the port that appears in bootloader mode, keep the verified dump, then put DIP 1 off. The restore command in bootloader mode is `stm32flash -w picocalc-keyboard-stock.bin -v -S 0x08000000 /dev/tty.usbserial-XXXX`. See the [ClockworkPi backup and restore instructions](https://github.com/clockworkpi/PicoCalc/wiki/Setting-Up-Arduino-Development-for-PicoCalc-keyboard#extracting-firmware).

After flashing, check normal boot and typing, both backlights, the power button, and the diagnostic's matrix and framing checks. Use 10 kHz for this comparison.
