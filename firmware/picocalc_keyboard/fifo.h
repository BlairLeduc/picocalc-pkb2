#ifndef FIFO_H
#define FIFO_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t key;
    uint8_t state;
} fifo_item;

uint8_t fifo_count(void);
void fifo_flush(void);
bool fifo_enqueue(fifo_item item);
void fifo_enqueue_force(fifo_item item);
fifo_item fifo_dequeue(void);

#endif
