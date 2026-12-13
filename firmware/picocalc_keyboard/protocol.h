#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdint.h>

/*
 * Wire protocol for the PicoCalc southbridge at I2C address 0x1F.
 *
 * A transaction is a write of the register number, then a read of the
 * reply. OR 0x80 into the register number to write; the next byte is the
 * value. Reply layouts match the stock firmware where a register exists
 * there. Registers 0x10 and above are new.
 *
 * Cooked mode is the power-on default: Shift, Alt and Caps Lock rewrite
 * the keycode, and a Shift alternate of zero still reports the base key.
 * That last case is Left, Right, Space and Backspace, which the stock
 * firmware dropped entirely, release included.
 */

#define I2C_ADDR 0x1F

#define REG_VER  0x01
#define REG_CFG  0x02
#define REG_INT  0x03
#define REG_KEY  0x04
#define REG_BKL  0x05
#define REG_DEB  0x06
#define REG_FRQ  0x07
#define REG_RST  0x08
#define REG_FIF  0x09
#define REG_BK2  0x0A
#define REG_BAT  0x0B
#define REG_C64_MTX 0x0C
#define REG_C64_JS  0x0D
#define REG_OFF  0x0E
#define REG_MTX  0x10
#define REG_EVT  0x11
#define REG_SIG  0x12

#define REG_WRITE 0x80

#define FW_VER_BYTE 0x20
#define FW_SIG_0 'P'
#define FW_SIG_1 'K'
#define FW_SIG_2 'B'
#define FW_SIG_3 '2'

#define CFG_OVERFLOW_ON  (1u << 0)
#define CFG_OVERFLOW_INT (1u << 1)
#define CFG_CAPSLOCK_INT (1u << 2)
#define CFG_NUMLOCK_INT  (1u << 3)
#define CFG_KEY_INT      (1u << 4)
#define CFG_PANIC_INT    (1u << 5)
#define CFG_REPORT_MODS  (1u << 6)
#define CFG_USE_MODS     (1u << 7)

/* Stock reg_init(). USE_MODS and REPORT_MODS are what hosts observe today. */
#define CFG_BOOT (CFG_OVERFLOW_INT | CFG_KEY_INT | CFG_REPORT_MODS | CFG_USE_MODS)

/* Raw keys, modifiers still reported. Recommended for new host software. */
#define CFG_RAW CFG_REPORT_MODS

#define KEY_STATE_IDLE     0
#define KEY_STATE_PRESSED  1
#define KEY_STATE_HOLD     2
#define KEY_STATE_RELEASED 3

#define KEY_MOD_ALT  0xA1
#define KEY_MOD_SHL  0xA2
#define KEY_MOD_SHR  0xA3
#define KEY_MOD_SYM  0xA4
#define KEY_MOD_CTRL 0xA5

#define KEY_BACKSPACE 0x08
#define KEY_TAB       0x09
#define KEY_ENTER     0x0A

#define KEY_ESC        0xB1
#define KEY_UP         0xB5
#define KEY_DOWN       0xB6
#define KEY_LEFT       0xB4
#define KEY_RIGHT      0xB7

#define KEY_BREAK      0xD0
#define KEY_INSERT     0xD1
#define KEY_HOME       0xD2
#define KEY_DEL        0xD4
#define KEY_END        0xD5
#define KEY_PAGE_UP    0xD6
#define KEY_PAGE_DOWN  0xD7

#define KEY_CAPS_LOCK  0xC1

#define KEY_F1  0x81
#define KEY_F2  0x82
#define KEY_F3  0x83
#define KEY_F4  0x84
#define KEY_F5  0x85
#define KEY_F6  0x86
#define KEY_F7  0x87
#define KEY_F8  0x88
#define KEY_F9  0x89
#define KEY_F10 0x90

#define KEY_POWER 0x91

#define KEY_CAPSLOCK_BIT (1u << 5)
#define KEY_NUMLOCK_BIT  (1u << 6)
#define KEY_COUNT_MASK   0x1F

#define FIFO_SIZE 31
#define EVT_MAX   8

#define KBD_COLS  8
#define KBD_ROWS  7
#define KBD_BTNS  12
#define KBD_CELLS (KBD_COLS * KBD_ROWS + KBD_BTNS)

#define MOD_NONE 0
#define MOD_ALT  1
#define MOD_CTRL 2
#define MOD_SHL  3
#define MOD_SHR  4

#define KEY_POLL_MS  16
#define KEY_HOLD_MS  300
#define KEY_REPEAT_MS 100

#define LCD_BACKLIGHT_STEP 16
#define KBD_BACKLIGHT_STEP 32
#define LCD_LEVEL_BOOT     (LCD_BACKLIGHT_STEP * 2)

#define POWER_OFF_MIN_S 6u
#define RESET_GRACE_MS 20u

#define MTX_REPLY_LEN 11
#define EVT_REPLY_LEN (1 + EVT_MAX * 2)
#define C64_MTX_LEN   10
#define SIG_LEN       4

/* REG_MTX modifier byte, active high, physical at the end of the scan. */
#define MTX_SHL  (1u << 0)
#define MTX_SHR  (1u << 1)
#define MTX_CTRL (1u << 2)
#define MTX_ALT  (1u << 3)
#define MTX_CAPS (1u << 4)

#define BL_DIRTY_LCD 0x01
#define BL_DIRTY_KBD 0x02

#endif
