#ifndef CRIT_H
#define CRIT_H

#include <stdint.h>

/* Main and the I2C callbacks share state. Restore the caller's interrupt
 * mask because some of these sections also run inside a callback. */
#if defined(ARDUINO)
#include <Arduino.h>
static inline uint32_t crit_enter(void)
{
    uint32_t state = __get_PRIMASK();
    __disable_irq();
    return state;
}
static inline void crit_exit(uint32_t state) { __set_PRIMASK(state); }
#else
static inline uint32_t crit_enter(void) { return 0; }
static inline void crit_exit(uint32_t state) { (void)state; }
#endif

#endif
