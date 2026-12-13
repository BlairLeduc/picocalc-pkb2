#include "fifo.h"

#include "crit.h"
#include "protocol.h"

static struct {
    fifo_item items[FIFO_SIZE];
    uint8_t count;
    uint8_t read_idx;
    uint8_t write_idx;
} fifo;

uint8_t fifo_count(void)
{
    return fifo.count;
}

void fifo_flush(void)
{
    uint32_t irq_state = crit_enter();
    fifo.write_idx = 0;
    fifo.read_idx = 0;
    fifo.count = 0;
    crit_exit(irq_state);
}

bool fifo_enqueue(fifo_item item)
{
    bool ok;

    uint32_t irq_state = crit_enter();
    if (fifo.count >= FIFO_SIZE) {
        ok = false;
    } else {
        fifo.items[fifo.write_idx] = item;
        fifo.write_idx = (uint8_t)((fifo.write_idx + 1u) % FIFO_SIZE);
        fifo.count++;
        ok = true;
    }
    crit_exit(irq_state);
    return ok;
}

void fifo_enqueue_force(fifo_item item)
{
    uint32_t irq_state = crit_enter();
    if (fifo.count < FIFO_SIZE) {
        fifo.items[fifo.write_idx] = item;
        fifo.write_idx = (uint8_t)((fifo.write_idx + 1u) % FIFO_SIZE);
        fifo.count++;
    } else {
        fifo.items[fifo.write_idx] = item;
        fifo.write_idx = (uint8_t)((fifo.write_idx + 1u) % FIFO_SIZE);
        fifo.read_idx = (uint8_t)((fifo.read_idx + 1u) % FIFO_SIZE);
    }
    crit_exit(irq_state);
}

fifo_item fifo_dequeue(void)
{
    fifo_item item = {0, 0};

    uint32_t irq_state = crit_enter();
    if (fifo.count > 0) {
        item = fifo.items[fifo.read_idx];
        fifo.read_idx = (uint8_t)((fifo.read_idx + 1u) % FIFO_SIZE);
        fifo.count--;
    }
    crit_exit(irq_state);
    return item;
}
