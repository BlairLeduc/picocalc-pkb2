#ifndef KEYMAP_H
#define KEYMAP_H

#include <stdint.h>

#include "protocol.h"

typedef struct {
    uint8_t code;
    uint8_t symbol;
    uint8_t mod;
} keymap_cell;

const keymap_cell *keymap_get(int index);
int keymap_index_code(uint8_t code);
int keymap_index_mod(uint8_t mod);

#endif
