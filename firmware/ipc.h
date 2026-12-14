#pragma once
#include <stdint.h>
typedef struct {
    uint32_t id, ticks, cycles, error;
    int32_t mg[3];
    uint32_t request, magnitude2, ack;
} shared_t;
/* CPU0 data cache remains disabled. Mailbox above its descending stack. */
#define IPC ((volatile shared_t *)0x22080000UL)
