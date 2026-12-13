# PicoCalc keyboard diagnostic

This USB/UART console program runs on the Raspberry Pi Pico inside the PicoCalc. Use it with the installed southbridge firmware to capture a baseline, then run the same program with the replacement. It polls the keyboard over i2c1 on GPIO 6/7 at 10 kHz and sends no power, reset, brightness, or configuration writes.

## Build

With Pico SDK 2.2.0 and its ARM toolchain available:

```sh
export PICO_SDK_PATH=/path/to/pico-sdk
cmake -S diagnostic -B build/diagnostic-pico2 -DPICO_BOARD=pico2
cmake --build build/diagnostic-pico2
```

For an RP2040 board, use `-DPICO_BOARD=pico` and a separate build directory. Load the resulting `picocalc_keyboard_diagnostic.uf2` onto the Pico using its usual workflow. If that requires replacing the installed Pico application, keep its UF2 handy. Open the Pico's USB CDC console or the PicoCalc UART at 115200 baud with DIP 1 off. Type `?` to display the menu.

## Before flashing the southbridge

1. Type `s` to record version, LCD and keyboard backlight levels, and battery state.
2. Type `f` with all keys released. It discards pending FIFO events and announces when the trace starts. Type a few ordinary keys, hold each arrow and Delete long enough to repeat, and release them. Try Shift+Left, Shift+Up, and holding Left while pressing Shift and releasing Left. Test both backlights with the usual Alt shortcuts and briefly press the power button.
3. Type `q` to stop polling before rebooting or returning to the loader. Save the console output as the baseline.

## With PKB2 installed

1. Repeat the baseline at the same speed. In normal PicoMite use, also verify that boot, typing, backlights, battery indication and the power button work.
2. Type `m` to verify the signature and log matrix changes. Hold Shift+Left and confirm both bits are set at the same time. Hold both Shift keys, then release them individually. Check that the displayed state returns to all keys up.
3. Type `r`. It sends an oversized selection for the version register, checks the rejected reply, then checks that the next valid LCD-register read succeeds. The console should print `Oversized select rejected: yes, next register read: OK`.
4. Type `q` to stop polling before rebooting.
