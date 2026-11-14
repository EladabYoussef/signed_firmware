#pragma once
#include <stdint.h>

typedef enum sectors_e {
    SECTOR_A,
    SECTOR_B
}sectors_e;

void flash_erase_main_app(sectors_e sector);
void flash_write_main_app(sectors_e sector, uint32_t address,
    const uint8_t *data,
    uint32_t length);