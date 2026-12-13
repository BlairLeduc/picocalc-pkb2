#include "device.h"

#include <string.h>

#include "crit.h"
#include "fifo.h"
#include "keymap.h"

static struct {
    uint8_t state;
    uint8_t key;
    bool shortcut;
    bool repeat_press;
    uint32_t hold_start;
    uint32_t last_repeat;
} cell[KBD_CELLS];

static bool mod_down[5];
static bool caps;
static bool output_on;
static bool scanned;
static uint32_t last_scan_ms;

static volatile uint8_t cfg;
static uint8_t bat;
static uint8_t lcd_level;
static uint8_t kbd_level;
static volatile uint8_t bl_dirty;
static volatile uint32_t poweroff_at_ms;
static volatile bool poweroff_armed;
static volatile uint32_t reset_at_ms;
static volatile bool reset_armed;

static uint8_t published[MTX_REPLY_LEN];
static uint8_t reply[EVT_REPLY_LEN];
static uint8_t reply_len;

static void (*battery_hook)(void);

static void mark_bl(uint8_t bit)
{
    uint32_t irq_state = crit_enter();
    bl_dirty = (uint8_t)(bl_dirty | bit);
    crit_exit(irq_state);
}

static int quantize_lcd(int val)
{
    val = (val / LCD_BACKLIGHT_STEP) * LCD_BACKLIGHT_STEP;
    if (val < LCD_BACKLIGHT_STEP)
        val = LCD_BACKLIGHT_STEP;
    if (val > 240)
        val = 240;
    return val;
}

static int quantize_kbd(int val)
{
    val = (val / KBD_BACKLIGHT_STEP) * KBD_BACKLIGHT_STEP;
    if (val < KBD_BACKLIGHT_STEP)
        val = 0;
    if (val > 240)
        val = 0;
    return val;
}

static void set_lcd(int val)
{
    lcd_level = (uint8_t)quantize_lcd(val);
    mark_bl(BL_DIRTY_LCD);
}

static void set_kbd(int val)
{
    kbd_level = (uint8_t)quantize_kbd(val);
    mark_bl(BL_DIRTY_KBD);
}

static void enqueue(uint8_t key, uint8_t state)
{
    fifo_item item;

    if (!output_on || key == 0)
        return;
    item.key = key;
    item.state = state;
    if (!fifo_enqueue(item) && (cfg & CFG_OVERFLOW_ON))
        fifo_enqueue_force(item);
}

static uint8_t modifier_code(uint8_t mod)
{
    switch (mod) {
    case MOD_ALT:  return KEY_MOD_ALT;
    case MOD_CTRL: return KEY_MOD_CTRL;
    case MOD_SHL:  return KEY_MOD_SHL;
    case MOD_SHR:  return KEY_MOD_SHR;
    default:       return 0;
    }
}

static bool repeats_as_press(uint8_t key, bool cooked)
{
    return (key >= 32 && key <= 127)
        || key == KEY_ENTER
        || key == KEY_TAB
        || key == KEY_BACKSPACE
        || (cooked &&
            (key == KEY_DEL || key == KEY_LEFT || key == KEY_UP ||
             key == KEY_DOWN || key == KEY_RIGHT));
}

static void alt_action(uint8_t chr)
{
    if (chr == ',')
        set_lcd((int)lcd_level - LCD_BACKLIGHT_STEP);
    else if (chr == '.')
        set_lcd((int)lcd_level + LCD_BACKLIGHT_STEP);
    else if (chr == ' ')
        set_kbd((int)kbd_level + KBD_BACKLIGHT_STEP);
    else if (chr == 'B' && battery_hook)
        battery_hook();
}

static uint8_t translate(const keymap_cell *e, bool *shortcut)
{
    uint8_t chr = e->code;
    bool shift = mod_down[MOD_SHL] || mod_down[MOD_SHR];
    bool alt = mod_down[MOD_ALT];

    if (shift && (chr < 'A' || chr > 'Z')) {
        /* Stock firmware sent nothing when the alternate was zero, so
         * Shift+Left, Shift+Right, Shift+Space and Shift+Backspace never
         * arrived, and neither did the release. Report the base key. */
        if (e->symbol != 0)
            return e->symbol;
        return chr;
    }
    if (caps && chr >= 'A' && chr <= 'Z')
        return chr;
    if (alt) {
        if (chr == ',' || chr == '.' || chr == ' ' || chr == 'B') {
            *shortcut = true;
            return chr;
        }
        if (chr == 'I')
            return KEY_INSERT;
        return chr;
    }
    if (!shift && chr >= 'A' && chr <= 'Z')
        return (uint8_t)(chr + ('a' - 'A'));
    return chr;
}

static void produce(int index, const keymap_cell *e, uint8_t state)
{
    if (state == KEY_STATE_PRESSED) {
        uint8_t settings = cfg;
        bool cooked = (settings & CFG_USE_MODS) != 0;
        bool shortcut = false;
        uint8_t key = e->code;

        if (e->mod != MOD_NONE) {
            key = (settings & CFG_REPORT_MODS) ? modifier_code(e->mod) : 0;
        } else {
            if (e->code == KEY_CAPS_LOCK)
                caps = !caps;
            if (cooked)
                key = translate(e, &shortcut);
        }
        cell[index].key = key;
        cell[index].shortcut = shortcut;
        cell[index].repeat_press = repeats_as_press(key, cooked);
    }

    if (cell[index].shortcut) {
        if (state == KEY_STATE_RELEASED)
            alt_action(cell[index].key);
        return;
    }
    if (state == KEY_STATE_HOLD && cell[index].repeat_press)
        state = KEY_STATE_PRESSED;
    enqueue(cell[index].key, state);
}

static void step_cell(int index, bool down, uint32_t now)
{
    const keymap_cell *e = keymap_get(index);

    switch (cell[index].state) {
    case KEY_STATE_IDLE:
        if (!down)
            break;
        if (e->mod != MOD_NONE)
            mod_down[e->mod] = true;
        cell[index].state = KEY_STATE_PRESSED;
        cell[index].hold_start = now;
        cell[index].last_repeat = now;
        produce(index, e, KEY_STATE_PRESSED);
        break;

    case KEY_STATE_PRESSED:
        if (!down) {
            cell[index].state = KEY_STATE_RELEASED;
            produce(index, e, KEY_STATE_RELEASED);
        } else if ((now - cell[index].hold_start) > KEY_HOLD_MS) {
            cell[index].state = KEY_STATE_HOLD;
            cell[index].last_repeat = now;
            produce(index, e, KEY_STATE_HOLD);
        }
        break;

    case KEY_STATE_HOLD:
        if (!down) {
            cell[index].state = KEY_STATE_RELEASED;
            produce(index, e, KEY_STATE_RELEASED);
        } else if ((now - cell[index].last_repeat) > KEY_REPEAT_MS) {
            cell[index].last_repeat = now;
            produce(index, e, KEY_STATE_HOLD);
        }
        break;

    case KEY_STATE_RELEASED:
        /* One scan later, as in the stock list. A key processed earlier
         * in this same scan still sees the modifier. */
        if (e->mod != MOD_NONE)
            mod_down[e->mod] = false;
        cell[index].state = KEY_STATE_IDLE;
        break;

    default:
        cell[index].state = KEY_STATE_IDLE;
        break;
    }
}

static void publish_matrix(const bool down[KBD_CELLS])
{
    uint8_t image[MTX_REPLY_LEN];
    uint8_t arrows = 0xFF;
    uint8_t mods = 0;
    int c, r, i;

    image[0] = REG_MTX;
    for (c = 0; c < KBD_COLS; c++) {
        uint8_t col = 0;
        for (r = 0; r < KBD_ROWS; r++) {
            if (!down[r * KBD_COLS + c])
                col |= (uint8_t)(1u << r);
        }
        if (!down[KBD_COLS * KBD_ROWS + c])
            col |= 0x80;
        image[1 + c] = col;
    }
    for (i = 0; i < 4; i++) {
        if (down[KBD_COLS * KBD_ROWS + 8 + i])
            arrows = (uint8_t)(arrows & ~(1u << i));
    }
    if (down[KBD_COLS * KBD_ROWS + 2])
        mods |= MTX_SHL;
    if (down[KBD_COLS * KBD_ROWS + 3])
        mods |= MTX_SHR;
    if (down[KBD_COLS * KBD_ROWS + 1])
        mods |= MTX_CTRL;
    if (down[KBD_COLS * KBD_ROWS + 0])
        mods |= MTX_ALT;
    if (caps)
        mods |= MTX_CAPS;

    uint32_t irq_state = crit_enter();
    memcpy(published, image, KBD_COLS + 1);
    published[9] = arrows;
    published[10] = mods;
    crit_exit(irq_state);
}

void device_init(void)
{
    memset(cell, 0, sizeof cell);
    memset(mod_down, 0, sizeof mod_down);
    caps = false;
    output_on = false;
    scanned = false;
    last_scan_ms = 0;
    cfg = CFG_BOOT;
    bat = 0;
    lcd_level = LCD_LEVEL_BOOT;
    kbd_level = 0;
    bl_dirty = 0;
    poweroff_armed = false;
    poweroff_at_ms = 0;
    reset_armed = false;
    reset_at_ms = 0;
    battery_hook = 0;
    reply[0] = 0;
    reply[1] = 0;
    reply_len = 2;
    memset(published, 0xFF, sizeof published);
    published[0] = REG_MTX;
    published[10] = 0;
    fifo_flush();
}

void device_enable_keys(void)
{
    output_on = true;
}

void device_set_battery_hook(void (*fn)(void))
{
    battery_hook = fn;
}

bool device_scan_due(uint32_t now_ms)
{
    return !scanned || (now_ms - last_scan_ms) > KEY_POLL_MS;
}

void device_scan(const bool down[KBD_CELLS], uint32_t now_ms)
{
    int i;

    if (!device_scan_due(now_ms))
        return;
    scanned = true;
    last_scan_ms = now_ms;

    for (i = 0; i < KBD_CELLS; i++)
        step_cell(i, down[i], now_ms);
    publish_matrix(down);
}

static void reply_bytes(const uint8_t *src, uint8_t n)
{
    memset(reply, 0, sizeof reply);
    if (n > sizeof reply)
        n = (uint8_t)sizeof reply;
    memcpy(reply, src, n);
    reply_len = n;
}

static void reply_pair(uint8_t a, uint8_t b)
{
    uint8_t pair[2];

    pair[0] = a;
    pair[1] = b;
    reply_bytes(pair, 2);
}

static void handle_read(uint8_t reg)
{
    fifo_item item;
    uint8_t buf[EVT_REPLY_LEN];
    uint8_t n;
    uint32_t irq_state;

    switch (reg) {
    case REG_VER:
        reply_pair(0x00, FW_VER_BYTE);
        break;
    case REG_CFG:
        reply_pair(0x00, cfg);
        break;
    case REG_KEY:
        reply_pair((uint8_t)((fifo_count() & KEY_COUNT_MASK)
                             | (caps ? KEY_CAPSLOCK_BIT : 0)),
                   0);
        break;
    case REG_BKL:
        reply_pair(REG_BKL, lcd_level);
        break;
    case REG_FIF:
        item = fifo_dequeue();
        reply_pair(item.state, item.key);
        break;
    case REG_BK2:
        reply_pair(REG_BK2, kbd_level);
        break;
    case REG_BAT:
        reply_pair(REG_BAT, bat);
        break;
    case REG_C64_MTX:
        memset(buf, 0, sizeof buf);
        irq_state = crit_enter();
        buf[0] = REG_C64_MTX;
        memcpy(buf + 1, published + 1, KBD_COLS);
        crit_exit(irq_state);
        buf[9] = 0xFF;
        reply_bytes(buf, C64_MTX_LEN);
        break;
    case REG_C64_JS:
        /* Retired. The stock register was cleared on every main-loop pass,
         * so a host almost always read "nothing pressed". */
        reply_pair(REG_C64_JS, 0xFF);
        break;
    case REG_OFF:
        reply_pair(REG_OFF, 1);
        break;
    case REG_MTX:
        irq_state = crit_enter();
        memcpy(buf, published, MTX_REPLY_LEN);
        crit_exit(irq_state);
        reply_bytes(buf, MTX_REPLY_LEN);
        break;
    case REG_EVT:
        memset(buf, 0, sizeof buf);
        n = 0;
        while (n < EVT_MAX && fifo_count() > 0) {
            item = fifo_dequeue();
            buf[1 + n * 2] = item.state;
            buf[2 + n * 2] = item.key;
            n++;
        }
        buf[0] = n;
        reply_bytes(buf, EVT_REPLY_LEN);
        break;
    case REG_SIG:
        buf[0] = FW_SIG_0;
        buf[1] = FW_SIG_1;
        buf[2] = FW_SIG_2;
        buf[3] = FW_SIG_3;
        reply_bytes(buf, SIG_LEN);
        break;
    case REG_RST:
        reply_pair(0, 0);
        break;
    default:
        reply_pair(0, 0);
        break;
    }
}

void device_on_i2c_rx(const uint8_t *data, uint8_t len, uint32_t now_ms)
{
    uint8_t reg;
    uint8_t value;
    bool is_write;

    if (len == 0)
        return;
    is_write = (data[0] & REG_WRITE) != 0;
    if (len != (is_write ? 2 : 1)) {
        reply_pair(0, 0);
        return;
    }
    reg = (uint8_t)(data[0] & ~REG_WRITE);
    value = is_write ? data[1] : 0;

    if (is_write && reg == REG_CFG) {
        cfg = value;
    } else if (is_write && reg == REG_BKL) {
        set_lcd(value);
    } else if (is_write && reg == REG_BK2) {
        set_kbd(value);
    } else if (is_write && reg == REG_OFF) {
        if (value < POWER_OFF_MIN_S)
            value = POWER_OFF_MIN_S;
        poweroff_at_ms = now_ms + (uint32_t)value * 1000u;
        poweroff_armed = true;
    } else if (reg == REG_RST) {
        uint32_t delay_ms = is_write ? (uint32_t)value * 1000u : 1000u;
        if (delay_ms == 0)
            delay_ms = RESET_GRACE_MS;
        reset_at_ms = now_ms + delay_ms;
        reset_armed = true;
    }

    if (is_write && (reg == REG_FIF || reg == REG_EVT))
        reply_pair(0, 0);
    else
        handle_read(reg);
}

uint8_t device_reply(const uint8_t **data)
{
    *data = reply;
    return reply_len;
}

void device_inject(uint8_t key, uint8_t state)
{
    enqueue(key, state);
}

void device_set_battery(uint8_t packed)
{
    bat = packed;
}

uint8_t device_lcd_level(void)
{
    return lcd_level;
}

uint8_t device_kbd_level(void)
{
    return kbd_level;
}

uint8_t device_take_backlight_dirty(void)
{
    uint8_t dirty;

    uint32_t irq_state = crit_enter();
    dirty = bl_dirty;
    bl_dirty = 0;
    crit_exit(irq_state);
    return dirty;
}

bool device_take_poweroff_due(uint32_t now_ms)
{
    bool due;
    uint32_t irq_state = crit_enter();
    due = poweroff_armed && (int32_t)(now_ms - poweroff_at_ms) >= 0;
    if (due)
        poweroff_armed = false;
    crit_exit(irq_state);
    return due;
}

bool device_reset_due(uint32_t now_ms)
{
    return reset_armed && (int32_t)(now_ms - reset_at_ms) >= 0;
}
