#pragma once
#include <stdint.h>
#include <stdbool.h>
#define APP 0x02010000u
#define CAPACITY (384u*1024)
void receive_block(const uint8_t *p);
void disk_init(void);
