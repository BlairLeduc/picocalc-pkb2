#ifndef DEVICE_H
#define DEVICE_H

#include <stdbool.h>
#include <stdint.h>

#include "protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

void device_init(void);
void device_enable_keys(void);
void device_set_battery_hook(void (*fn)(void));

/* True when the next device_scan will accept a sample. The matrix period
 * is KEY_POLL_MS, the same 16 ms the stock firmware scanned at. */
bool device_scan_due(uint32_t now_ms);

/* down[i] is true when that cell is physically down. A call closer than
 * KEY_POLL_MS to the previous accepted scan is ignored. */
void device_scan(const bool down[KBD_CELLS], uint32_t now_ms);

/* Slave receive callback. Fills the buffer returned by device_reply. */
void device_on_i2c_rx(const uint8_t *data, uint8_t len, uint32_t now_ms);
uint8_t device_reply(const uint8_t **data);

void device_inject(uint8_t key, uint8_t state);
void device_set_battery(uint8_t packed);

uint8_t device_lcd_level(void);
uint8_t device_kbd_level(void);
uint8_t device_take_backlight_dirty(void);
bool device_take_poweroff_due(uint32_t now_ms);
bool device_reset_due(uint32_t now_ms);

#ifdef __cplusplus
}
#endif

#endif
