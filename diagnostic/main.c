#include <stdio.h>
#include <string.h>

#include "hardware/i2c.h"
#include "pico/stdlib.h"
#include "protocol.h"

#define SB_I2C i2c1
#define SB_SDA 6u
#define SB_SCL 7u
#define SB_HZ 10000u
#define TIMEOUT_US 20000u
#define POLL_MS 30u

static bool transact(const uint8_t *select, size_t n, uint8_t *reply, size_t len)
{
    return i2c_write_timeout_us(SB_I2C, I2C_ADDR, select, n, false, TIMEOUT_US) == (int)n &&
           i2c_read_timeout_us(SB_I2C, I2C_ADDR, reply, len, false, TIMEOUT_US) == (int)len;
}

static bool read_reg(uint8_t reg, uint8_t *reply, size_t len)
{
    return transact(&reg, 1, reply, len);
}

static bool is_pkb2(void)
{
    const uint8_t expected[SIG_LEN] = {FW_SIG_0, FW_SIG_1, FW_SIG_2, FW_SIG_3};
    uint8_t reply[SIG_LEN];

    return read_reg(REG_SIG, reply, sizeof reply) &&
           memcmp(reply, expected, sizeof expected) == 0;
}

static void framing_check(void)
{
    // Overlong read select for a harmless register. The next select must work.
    const uint8_t oversized[] = {REG_VER, 0, 0, 0, 0, 0};
    uint8_t invalid_reply[2], next_reply[2];

    bool rejected = transact(oversized, sizeof oversized, invalid_reply, 2) &&
                    invalid_reply[0] == 0 && invalid_reply[1] == 0;
    bool recovered = read_reg(REG_BKL, next_reply, 2) && next_reply[0] == REG_BKL;
    printf("Oversized select rejected: %s, next register read: %s\n",
           rejected ? "yes" : "FAIL", recovered ? "OK" : "FAIL");
}

static void read_board_status(void)
{
    const uint8_t regs[] = {REG_VER, REG_BKL, REG_BK2, REG_BAT};

    for (size_t i = 0; i < sizeof regs; ++i) {
        uint8_t r[2];
        if (read_reg(regs[i], r, 2))
            printf("reg %02X: %02X %02X\n", regs[i], r[0], r[1]);
        else
            printf("reg %02X: I2C error\n", regs[i]);
    }
}

static bool start_fifo_trace(void)
{
    // Matrix reads leave the FIFO alone, so discard any buffered events first.
    for (unsigned pending = 0; pending <= FIFO_SIZE; ++pending) {
        uint8_t r[2];
        if (!read_reg(REG_FIF, r, 2)) {
            puts("Could not clear pending FIFO events");
            return false;
        }
        if (r[0] == 0 && r[1] == 0) {
            printf("Discarded %u pending FIFO events. Trace started.\n", pending);
            return true;
        }
    }
    puts("FIFO is still active. Release the keys and press f again.");
    return false;
}

static bool poll_fifo(void)
{
    for (unsigned i = 0; i < 4; ++i) {
        uint8_t r[2];
        if (!read_reg(REG_FIF, r, 2))
            return false;
        if (r[0] == 0 && r[1] == 0)
            break;
        printf("%lu ms FIFO state=%u key=%02X\n",
               (unsigned long)to_ms_since_boot(get_absolute_time()), r[0], r[1]);
    }
    return true;
}

static bool poll_matrix(uint8_t prev[MTX_REPLY_LEN])
{
    uint8_t m[MTX_REPLY_LEN];
    if (!read_reg(REG_MTX, m, sizeof m) || m[0] != REG_MTX)
        return false;

    if (memcmp(m, prev, sizeof m) == 0)
        return true;

    memcpy(prev, m, sizeof m);
    printf("%lu ms MTX LShift=%u RShift=%u Ctrl=%u Alt=%u  arrows RUDL=%u%u%u%u  cols",
           (unsigned long)to_ms_since_boot(get_absolute_time()),
           !!(m[10] & MTX_SHL), !!(m[10] & MTX_SHR), !!(m[10] & MTX_CTRL),
           !!(m[10] & MTX_ALT),
           !(m[9] & 1), !(m[9] & 2), !(m[9] & 4), !(m[9] & 8));
    for (size_t col = 1; col <= KBD_COLS; ++col)
        printf(" %02X", m[col]);
    putchar('\n');
    return true;
}

int main(void)
{
    stdio_init_all();
    i2c_init(SB_I2C, SB_HZ);
    gpio_set_function(SB_SDA, GPIO_FUNC_I2C);
    gpio_set_function(SB_SCL, GPIO_FUNC_I2C);
    gpio_pull_up(SB_SDA);
    gpio_pull_up(SB_SCL);

    const char *help = "f: FIFO trace   s: status   m: PKB2 matrix   "
                       "r: PKB2 framing check   q: stop   ?: help";
    puts(help);
    int mode = 0;
    bool failed = false;
    uint8_t prev[MTX_REPLY_LEN] = {0};

    while (true) {
        int command = getchar_timeout_us(mode ? 0 : 100000);
        switch (command) {
        case 'f':
            mode = start_fifo_trace() ? 'f' : 0;
            failed = false;
            break;
        case 's':
            read_board_status();
            break;
        case 'm':
        case 'r':
            mode = 0;
            if (!is_pkb2()) {
                puts("PKB2 signature absent or unreadable");
            } else if (command == 'r') {
                framing_check();
            } else {
                memset(prev, 0, sizeof prev);
                mode = 'm';
                failed = false;
            }
            break;
        case 'q':
            mode = 0;
            break;
        case '?':
            puts(help);
            break;
        }

        if (mode) {
            absolute_time_t next = make_timeout_time_ms(POLL_MS);
            bool ok = mode == 'f' ? poll_fifo() : poll_matrix(prev);
            if (!ok && !failed)
                puts("Keyboard poll failed");
            failed = !ok;
            sleep_until(next);
        }
    }
}
