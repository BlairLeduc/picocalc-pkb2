#include <stdio.h>
#include <string.h>

#include "device.h"
#include "keymap.h"

static int failures;
static bool down[KBD_CELLS];
static uint32_t now;

static void check(int cond, const char *expr, int line)
{
    if (!cond) {
        fprintf(stderr, "FAIL %d: %s\n", line, expr);
        failures++;
    }
}

#define CHECK(c) check(!!(c), #c, __LINE__)

static void reset_dev(void)
{
    memset(down, 0, sizeof down);
    now = 1000;
    device_init();
    device_enable_keys();
}

static void scan(void)
{
    device_scan(down, now);
}

static void step(uint32_t dt)
{
    now += dt;
    scan();
}

static int rx(uint8_t reg, uint8_t *out, int cap)
{
    const uint8_t *p;
    uint8_t n;
    int copy;

    device_on_i2c_rx(&reg, 1, now);
    n = device_reply(&p);
    copy = n < cap ? n : cap;
    memcpy(out, p, (size_t)copy);
    return n;
}

static void write_reg(uint8_t reg, uint8_t value)
{
    uint8_t frame[2];

    frame[0] = (uint8_t)(reg | REG_WRITE);
    frame[1] = value;
    device_on_i2c_rx(frame, 2, now);
}

static int cell_code(uint8_t code)
{
    int i = keymap_index_code(code);
    CHECK(i >= 0);
    return i;
}

static int cell_mod(uint8_t mod)
{
    int i = keymap_index_mod(mod);
    CHECK(i >= 0);
    return i;
}

/* Returns how many events were queued. Fills up to cap of them. */
static int drain(uint8_t *keys, uint8_t *states, int cap)
{
    int n = 0;

    for (;;) {
        uint8_t buf[2];
        int len = rx(REG_FIF, buf, 2);
        CHECK(len == 2);
        if (buf[0] == 0 && buf[1] == 0)
            break;
        if (n < cap) {
            states[n] = buf[0];
            keys[n] = buf[1];
        }
        n++;
        if (n > FIFO_SIZE + 4)
            break;
    }
    return n;
}

static void test_identity(void)
{
    uint8_t buf[8];

    reset_dev();
    CHECK(rx(REG_SIG, buf, 8) == SIG_LEN);
    CHECK(buf[0] == 'P' && buf[1] == 'K' && buf[2] == 'B' && buf[3] == '2');
    CHECK(rx(REG_VER, buf, 2) == 2);
    CHECK(buf[0] == 0x00 && buf[1] == FW_VER_BYTE);
    CHECK(rx(REG_CFG, buf, 2) == 2);
    CHECK(buf[0] == 0x00 && buf[1] == CFG_BOOT);
    CHECK(rx(REG_INT, buf, 2) == 2 && buf[0] == 0 && buf[1] == 0);
    CHECK(rx(REG_C64_JS, buf, 2) == 2);
    CHECK(buf[0] == REG_C64_JS && buf[1] == 0xFF);
}

static void test_shift_arrows(void)
{
    uint8_t keys[8], states[8];
    int left = cell_code(KEY_LEFT);
    int right = cell_code(KEY_RIGHT);
    int up = cell_code(KEY_UP);
    int shl = cell_mod(MOD_SHL);
    int n;

    reset_dev();
    down[shl] = true;
    down[left] = true;
    scan();
    n = drain(keys, states, 8);
    CHECK(n == 2);
    CHECK(keys[0] == KEY_MOD_SHL && states[0] == KEY_STATE_PRESSED);
    CHECK(keys[1] == KEY_LEFT && states[1] == KEY_STATE_PRESSED);

    down[left] = false;
    step(17);
    n = drain(keys, states, 8);
    CHECK(n == 1);
    CHECK(keys[0] == KEY_LEFT && states[0] == KEY_STATE_RELEASED);

    reset_dev();
    down[shl] = true;
    down[right] = true;
    scan();
    n = drain(keys, states, 8);
    CHECK(n == 2 && keys[1] == KEY_RIGHT);

    reset_dev();
    down[shl] = true;
    down[up] = true;
    scan();
    n = drain(keys, states, 8);
    CHECK(n == 2);
    CHECK(keys[1] == KEY_PAGE_UP && states[1] == KEY_STATE_PRESSED);
}

static void test_swallowed_text_keys(void)
{
    uint8_t keys[4], states[4];
    int shl = cell_mod(MOD_SHL);
    int sp = cell_code(' ');
    int bs = cell_code(KEY_BACKSPACE);
    int n;

    reset_dev();
    down[shl] = true;
    scan();
    drain(keys, states, 4);
    down[sp] = true;
    step(17);
    n = drain(keys, states, 4);
    CHECK(n == 1 && keys[0] == ' ');

    reset_dev();
    down[shl] = true;
    scan();
    drain(keys, states, 4);
    down[bs] = true;
    step(17);
    n = drain(keys, states, 4);
    CHECK(n == 1 && keys[0] == KEY_BACKSPACE);
}

static void test_cooked_letters(void)
{
    uint8_t keys[4], states[4];
    int shl = cell_mod(MOD_SHL);
    int a = cell_code('A');
    int one = cell_code('1');
    int n;

    reset_dev();
    down[a] = true;
    scan();
    n = drain(keys, states, 4);
    CHECK(n == 1 && keys[0] == 'a' && states[0] == KEY_STATE_PRESSED);

    reset_dev();
    down[shl] = true;
    down[a] = true;
    scan();
    n = drain(keys, states, 4);
    /* The letter is in the matrix, scanned before the Shift button. */
    CHECK(n == 2);
    CHECK(keys[0] == 'a' && keys[1] == KEY_MOD_SHL);

    reset_dev();
    down[shl] = true;
    scan();
    drain(keys, states, 4);
    down[a] = true;
    step(17);
    n = drain(keys, states, 4);
    CHECK(n == 1 && keys[0] == 'A');

    reset_dev();
    down[shl] = true;
    scan();
    drain(keys, states, 4);
    down[one] = true;
    step(17);
    n = drain(keys, states, 4);
    CHECK(n == 1 && keys[0] == '!');
}

static void test_release_identity(void)
{
    uint8_t keys[4], states[4];
    int shl = cell_mod(MOD_SHL);
    int a = cell_code('A');
    int up = cell_code(KEY_UP);
    int n;

    reset_dev();
    down[shl] = true;
    scan();
    drain(keys, states, 4);
    down[a] = true;
    step(17);
    drain(keys, states, 4);
    down[shl] = false;
    step(17);
    drain(keys, states, 4);
    step(17);
    down[a] = false;
    step(17);
    n = drain(keys, states, 4);
    CHECK(n == 1 && keys[0] == 'A' && states[0] == KEY_STATE_RELEASED);

    reset_dev();
    write_reg(REG_CFG, CFG_RAW);
    down[shl] = true;
    scan();
    drain(keys, states, 4);
    down[a] = true;
    step(17);
    n = drain(keys, states, 4);
    CHECK(n == 1 && keys[0] == 'A');
    down[shl] = false;
    step(17);
    drain(keys, states, 4);
    step(17);
    down[a] = false;
    step(17);
    n = drain(keys, states, 4);
    CHECK(n == 1 && keys[0] == 'A' && states[0] == KEY_STATE_RELEASED);

    reset_dev();
    down[up] = true;
    scan();
    n = drain(keys, states, 4);
    CHECK(n == 1 && keys[0] == KEY_UP && states[0] == KEY_STATE_PRESSED);
    down[shl] = true;
    step(17);
    drain(keys, states, 4);
    step(KEY_HOLD_MS);
    n = drain(keys, states, 4);
    CHECK(n == 1 && keys[0] == KEY_UP && states[0] == KEY_STATE_PRESSED);
    down[up] = false;
    step(17);
    n = drain(keys, states, 4);
    CHECK(n == 2 && keys[0] == KEY_MOD_SHL && states[0] == KEY_STATE_HOLD);
    CHECK(keys[1] == KEY_UP && states[1] == KEY_STATE_RELEASED);

    reset_dev();
    down[shl] = true;
    down[up] = true;
    scan();
    n = drain(keys, states, 4);
    CHECK(n == 2 && keys[1] == KEY_PAGE_UP && states[1] == KEY_STATE_PRESSED);
    down[shl] = false;
    step(17);
    drain(keys, states, 4);
    step(KEY_HOLD_MS);
    n = drain(keys, states, 4);
    CHECK(n == 1 && keys[0] == KEY_PAGE_UP && states[0] == KEY_STATE_HOLD);
    down[up] = false;
    step(17);
    n = drain(keys, states, 4);
    CHECK(n == 1 && keys[0] == KEY_PAGE_UP && states[0] == KEY_STATE_RELEASED);
}

static void test_alt_and_ctrl(void)
{
    uint8_t keys[4], states[4];
    int alt = cell_mod(MOD_ALT);
    int ctrl = cell_mod(MOD_CTRL);
    int f = cell_code('F');
    int comma = cell_code(',');
    int n;
    static int battery_shows;

    battery_shows = 0;
    reset_dev();
    down[alt] = true;
    scan();
    drain(keys, states, 4);
    down[f] = true;
    step(17);
    n = drain(keys, states, 4);
    CHECK(n == 1 && keys[0] == 'F');

    reset_dev();
    down[ctrl] = true;
    scan();
    drain(keys, states, 4);
    down[f] = true;
    step(17);
    n = drain(keys, states, 4);
    CHECK(n == 1 && keys[0] == 'f');

    reset_dev();
    down[alt] = true;
    scan();
    drain(keys, states, 4);
    down[comma] = true;
    step(17);
    n = drain(keys, states, 4);
    CHECK(n == 0);
    CHECK(device_lcd_level() == LCD_LEVEL_BOOT);
    down[alt] = false;
    step(17);
    drain(keys, states, 4);
    step(17);
    down[comma] = false;
    step(17);
    n = drain(keys, states, 4);
    CHECK(n == 0);
    CHECK(device_lcd_level() == LCD_LEVEL_BOOT - LCD_BACKLIGHT_STEP);

    reset_dev();
    down[comma] = true;
    scan();
    n = drain(keys, states, 4);
    CHECK(n == 1 && keys[0] == ',' && states[0] == KEY_STATE_PRESSED);
    down[alt] = true;
    step(17);
    drain(keys, states, 4);
    down[comma] = false;
    step(17);
    n = drain(keys, states, 4);
    CHECK(n == 1 && keys[0] == ',' && states[0] == KEY_STATE_RELEASED);
    CHECK(device_lcd_level() == LCD_LEVEL_BOOT);

    reset_dev();
    write_reg(REG_CFG, CFG_RAW);
    down[alt] = true;
    scan();
    drain(keys, states, 4);
    down[comma] = true;
    step(17);
    n = drain(keys, states, 4);
    CHECK(n == 1 && keys[0] == ',');
    CHECK(device_lcd_level() == LCD_LEVEL_BOOT);

    reset_dev();
    device_set_battery_hook((void (*)(void))0);
    (void)battery_shows;
}

static void test_raw_shift_up(void)
{
    uint8_t keys[4], states[4];
    int shl = cell_mod(MOD_SHL);
    int up = cell_code(KEY_UP);
    int n;

    reset_dev();
    write_reg(REG_CFG, CFG_RAW);
    down[shl] = true;
    down[up] = true;
    scan();
    n = drain(keys, states, 4);
    CHECK(n == 2);
    CHECK(keys[0] == KEY_MOD_SHL);
    CHECK(keys[1] == KEY_UP);
}

static void test_repeat(void)
{
    const uint8_t cooked_repeat_keys[] = {
        KEY_LEFT, KEY_UP, KEY_DOWN, KEY_RIGHT, KEY_DEL
    };
    uint8_t keys[4], states[4];
    int a = cell_code('A');
    int left = cell_code(KEY_LEFT);
    int n;

    reset_dev();
    down[a] = true;
    scan();
    drain(keys, states, 4);
    now = 1000 + KEY_HOLD_MS + 1;
    scan();
    n = drain(keys, states, 4);
    CHECK(n == 1 && keys[0] == 'a' && states[0] == KEY_STATE_PRESSED);
    now = 1000 + KEY_HOLD_MS + 1 + KEY_REPEAT_MS + 1;
    scan();
    n = drain(keys, states, 4);
    CHECK(n == 1 && states[0] == KEY_STATE_PRESSED);

    for (size_t i = 0; i < sizeof cooked_repeat_keys; ++i) {
        uint8_t code = cooked_repeat_keys[i];
        int index = cell_code(code);

        reset_dev();
        down[index] = true;
        scan();
        drain(keys, states, 4);
        step(KEY_HOLD_MS + 1);
        n = drain(keys, states, 4);
        CHECK(n == 1 && keys[0] == code && states[0] == KEY_STATE_PRESSED);
        down[index] = false;
        step(KEY_POLL_MS + 1);
        n = drain(keys, states, 4);
        CHECK(n == 1 && keys[0] == code && states[0] == KEY_STATE_RELEASED);
    }

    reset_dev();
    down[cell_mod(MOD_SHL)] = true;
    scan();
    drain(keys, states, 4);
    step(KEY_HOLD_MS + 1);
    n = drain(keys, states, 4);
    CHECK(n == 1 && keys[0] == KEY_MOD_SHL && states[0] == KEY_STATE_HOLD);

    reset_dev();
    write_reg(REG_CFG, CFG_RAW);
    down[left] = true;
    scan();
    drain(keys, states, 4);
    now = 1000 + KEY_HOLD_MS + 1;
    scan();
    n = drain(keys, states, 4);
    CHECK(n == 1 && keys[0] == KEY_LEFT && states[0] == KEY_STATE_HOLD);

    reset_dev();
    down[a] = true;
    scan();
    drain(keys, states, 4);
    down[a] = false;
    step(KEY_HOLD_MS + 1);
    n = drain(keys, states, 4);
    CHECK(n == 1 && keys[0] == 'a' && states[0] == KEY_STATE_RELEASED);
}

static void test_scan_gate(void)
{
    uint8_t keys[4], states[4];
    int a = cell_code('A');
    int n;

    reset_dev();
    down[a] = true;
    scan();
    CHECK(drain(keys, states, 4) == 1);
    down[a] = false;
    now += 10;
    scan();
    CHECK(drain(keys, states, 4) == 0);
    now += 10;
    scan();
    n = drain(keys, states, 4);
    CHECK(n == 1 && keys[0] == 'a' && states[0] == KEY_STATE_RELEASED);
}

static void test_matrix(void)
{
    uint8_t buf[MTX_REPLY_LEN];
    int a = cell_code('A');
    int left = cell_code(KEY_LEFT);
    int shl = cell_mod(MOD_SHL);
    int shr = cell_mod(MOD_SHR);
    int alt = cell_mod(MOD_ALT);
    int row = a / KBD_COLS;
    int col = a % KBD_COLS;

    reset_dev();
    down[a] = true;
    down[left] = true;
    down[shl] = true;
    down[shr] = true;
    down[alt] = true;
    scan();
    CHECK(rx(REG_MTX, buf, MTX_REPLY_LEN) == MTX_REPLY_LEN);
    CHECK(buf[0] == REG_MTX);
    CHECK((buf[1 + col] & (1u << row)) == 0);
    CHECK((buf[9] & (1u << 3)) == 0);
    CHECK((buf[10] & (MTX_SHL | MTX_SHR)) == (MTX_SHL | MTX_SHR));
    CHECK((buf[10] & MTX_ALT) != 0);
    CHECK((buf[1 + 0] & 0x80) == 0);

    CHECK(rx(REG_C64_MTX, buf, C64_MTX_LEN) == C64_MTX_LEN);
    CHECK(buf[0] == REG_C64_MTX);
    CHECK((buf[1 + col] & (1u << row)) == 0);
    CHECK(buf[9] == 0xFF);

    down[shl] = false;
    down[left] = false;
    step(17);
    CHECK(rx(REG_MTX, buf, MTX_REPLY_LEN) == MTX_REPLY_LEN);
    CHECK((buf[10] & (MTX_SHL | MTX_SHR)) == MTX_SHR);
    CHECK((buf[9] & (1u << 3)) != 0);

    down[shr] = false;
    step(17);
    CHECK(rx(REG_MTX, buf, MTX_REPLY_LEN) == MTX_REPLY_LEN);
    CHECK((buf[10] & (MTX_SHL | MTX_SHR)) == 0);
}

static void test_burst_and_overflow(void)
{
    uint8_t buf[EVT_REPLY_LEN];
    uint8_t keys[FIFO_SIZE + 2], states[FIFO_SIZE + 2];
    int a = cell_code('A');
    int n;
    int i;

    reset_dev();
    down[a] = true;
    scan();
    down[a] = false;
    step(17);
    down[cell_code('B')] = true;
    step(17);
    CHECK(rx(REG_EVT, buf, EVT_REPLY_LEN) == EVT_REPLY_LEN);
    CHECK(buf[0] == 3);
    CHECK(buf[1] == KEY_STATE_PRESSED && buf[2] == 'a');
    CHECK(buf[3] == KEY_STATE_RELEASED && buf[4] == 'a');
    CHECK(buf[5] == KEY_STATE_PRESSED && buf[6] == 'b');
    CHECK(rx(REG_FIF, buf, 2) == 2 && buf[0] == 0 && buf[1] == 0);

    reset_dev();
    for (i = 0; i < 16; i++) {
        down[a] = true;
        step(17);
        down[a] = false;
        step(17);
        step(17);
    }
    CHECK(rx(REG_KEY, buf, 2) == 2);
    CHECK((buf[0] & KEY_COUNT_MASK) == FIFO_SIZE);
    n = drain(keys, states, FIFO_SIZE + 2);
    CHECK(n == FIFO_SIZE);
    CHECK(keys[0] == 'a' && states[0] == KEY_STATE_PRESSED);

    reset_dev();
    write_reg(REG_CFG, (uint8_t)(CFG_BOOT | CFG_OVERFLOW_ON));
    for (i = 0; i < 16; i++) {
        down[a] = true;
        step(17);
        down[a] = false;
        step(17);
        step(17);
    }
    n = drain(keys, states, FIFO_SIZE + 2);
    CHECK(n == FIFO_SIZE);
    CHECK(keys[0] == 'a' && states[0] == KEY_STATE_RELEASED);
    CHECK(keys[FIFO_SIZE - 1] == 'a' && states[FIFO_SIZE - 1] == KEY_STATE_RELEASED);
}

static void test_caps_backlight_power(void)
{
    uint8_t keys[4], states[4];
    uint8_t buf[2];
    int caps = cell_code(KEY_CAPS_LOCK);
    int a = cell_code('A');
    int n;
    reset_dev();
    down[caps] = true;
    scan();
    n = drain(keys, states, 4);
    CHECK(n == 1 && keys[0] == KEY_CAPS_LOCK);
    down[caps] = false;
    step(17);
    drain(keys, states, 4);
    step(17);
    down[a] = true;
    step(17);
    n = drain(keys, states, 4);
    CHECK(n == 1 && keys[0] == 'A');
    CHECK(rx(REG_KEY, buf, 2) == 2);
    CHECK((buf[0] & KEY_CAPSLOCK_BIT) != 0);
    CHECK((buf[0] & KEY_NUMLOCK_BIT) == 0);

    reset_dev();
    write_reg(REG_BKL, 100);
    CHECK(device_lcd_level() == 96);
    CHECK((device_take_backlight_dirty() & BL_DIRTY_LCD) != 0);
    CHECK(rx(REG_BKL, buf, 2) == 2 && buf[0] == REG_BKL && buf[1] == 96);

    write_reg(REG_OFF, 1);
    CHECK(!device_take_poweroff_due(now + 5999));
    CHECK(device_take_poweroff_due(now + 6000));
    CHECK(!device_take_poweroff_due(now + 6001));
    CHECK(rx(REG_OFF, buf, 2) == 2 && buf[0] == REG_OFF && buf[1] == 1);

    now = 5000;
    write_reg(REG_RST, 2);
    CHECK(!device_reset_due(now));
    CHECK(!device_reset_due(now + 1999));
    CHECK(device_reset_due(now + 2000));

    device_set_battery(0x80 | 40);
    CHECK(rx(REG_BAT, buf, 2) == 2 && buf[1] == (0x80 | 40));
    device_inject(KEY_POWER, KEY_STATE_PRESSED);
    n = drain(keys, states, 4);
    CHECK(n == 1 && keys[0] == KEY_POWER && states[0] == KEY_STATE_PRESSED);
}

static void test_i2c_frames_and_deadlines(void)
{
    const uint8_t short_off[] = { REG_OFF | REG_WRITE };
    const uint8_t long_reset[] = { REG_RST | REG_WRITE, 0, 0, 0, 0 };
    const uint8_t long_fifo[] = { REG_FIF, 0 };
    uint8_t buf[2];

    reset_dev();
    device_on_i2c_rx(short_off, sizeof short_off, now);
    CHECK(!device_take_poweroff_due(now + 6000));
    device_on_i2c_rx(long_reset, sizeof long_reset, now);
    CHECK(!device_reset_due(now + 6000));
    write_reg(REG_BKL, 100);
    CHECK(rx(REG_BKL, buf, sizeof buf) == 2);
    CHECK(buf[0] == REG_BKL && buf[1] == 96);

    device_inject('a', KEY_STATE_PRESSED);
    device_on_i2c_rx(long_fifo, sizeof long_fifo, now);
    write_reg(REG_FIF, 0);
    write_reg(REG_EVT, 0);
    CHECK(rx(REG_FIF, buf, sizeof buf) == 2);
    CHECK(buf[0] == KEY_STATE_PRESSED && buf[1] == 'a');

    now = UINT32_MAX - 10u;
    write_reg(REG_OFF, 6);
    write_reg(REG_RST, 0);
    CHECK(!device_reset_due(now + RESET_GRACE_MS - 1));
    CHECK(device_reset_due(now + RESET_GRACE_MS));
    CHECK(!device_take_poweroff_due(now + 5999));
    CHECK(device_take_poweroff_due(now + 6000));

    reset_dev();
    CHECK(rx(REG_RST, buf, sizeof buf) == 2);
    CHECK(buf[0] == 0 && buf[1] == 0);
    CHECK(!device_reset_due(now + 999));
    CHECK(device_reset_due(now + 1000));

    reset_dev();
    write_reg(REG_OFF, 6);
    now += 1000;
    write_reg(REG_OFF, 10);
    CHECK(!device_take_poweroff_due(now + 9999));
    CHECK(device_take_poweroff_due(now + 10000));
}

int main(void)
{
    test_identity();
    test_shift_arrows();
    test_swallowed_text_keys();
    test_cooked_letters();
    test_release_identity();
    test_alt_and_ctrl();
    test_raw_shift_up();
    test_repeat();
    test_scan_gate();
    test_matrix();
    test_burst_and_overflow();
    test_caps_backlight_power();
    test_i2c_frames_and_deadlines();
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    printf("ok\n");
    return 0;
}
