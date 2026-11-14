#include "flash_helpers.h"
#include "stm32f4xx_hal.h"
#include "stm32f4xx_hal_flash.h"
#include "stm32f4xx_hal_flash_ex.h"
#include <stdint.h>

#define REGION_A_START_SECTOR (FLASH_SECTOR_2)
#define REGION_A_END_SECTOR (FLASH_SECTOR_7)
#define REGION_B_START_SECTOR (FLASH_SECTOR_8)
#define REGION_B_END_SECTOR (FLASH_SECTOR_11)
#define REGION_A_START_ADDRESS ((uint32_t)0x08008000)
#define REGION_B_START_ADDRESS ((uint32_t)0x08080000)
#define REGION_A_END_ADDRESS ((uint32_t)0x0807FFFF)
#define REGION_B_END_ADDRESS ((uint32_t)0x080FFFFF)

static void flash_invalidate_cache() {
    __HAL_FLASH_DATA_CACHE_DISABLE();
    __HAL_FLASH_INSTRUCTION_CACHE_DISABLE();
    __HAL_FLASH_DATA_CACHE_RESET();
    __HAL_FLASH_INSTRUCTION_CACHE_RESET();
    __HAL_FLASH_INSTRUCTION_CACHE_ENABLE();
    __HAL_FLASH_DATA_CACHE_ENABLE();
}

void flash_erase_main_app(sectors_e sector) {
    HAL_FLASH_Unlock();

    FLASH_EraseInitTypeDef erase_init;
    uint32_t sector_error = 0;
    switch(sector) {
        case SECTOR_A:
            erase_init.TypeErase = FLASH_TYPEERASE_SECTORS;
            erase_init.Sector = REGION_A_START_SECTOR;
            erase_init.NbSectors = REGION_A_END_SECTOR - REGION_A_START_SECTOR + 1;
            break;
        case SECTOR_B:
            erase_init.TypeErase = FLASH_TYPEERASE_SECTORS;
            erase_init.Sector = REGION_B_START_SECTOR;
            erase_init.NbSectors = REGION_B_END_SECTOR - REGION_B_START_SECTOR + 1;
            break;
        default:
            HAL_FLASH_Lock();
            return;
    }

    erase_init.VoltageRange = FLASH_VOLTAGE_RANGE_3;

    if(HAL_FLASHEx_Erase(&erase_init, &sector_error) != HAL_OK) {
        //i will be adding error handling here later
        flash_invalidate_cache();
        HAL_FLASH_Lock();
        return;
    }
    
    flash_invalidate_cache();
    HAL_FLASH_Lock();
}

void flash_write_main_app(sectors_e sector, 
                          uint32_t address, 
                          const uint32_t *data, 
                          uint32_t length) {
    
    switch(sector) {
        case SECTOR_A:
            if(address < REGION_A_START_ADDRESS || (address+length*4) >= REGION_A_END_ADDRESS) {
                return;
            }
            break;
        case SECTOR_B:
            if(address < REGION_B_START_ADDRESS || (address+length*4) >= REGION_B_END_ADDRESS) {
                return;
            }
            break;
        default:
            return;
    }

    HAL_FLASH_Unlock();
    for(int i = 0; i < length; i++) {
        if(HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, address + (i * 4), data[i]) != HAL_OK) {
            //i will be adding error handling here later
            break;
        }
    }
    flash_invalidate_cache();
    HAL_FLASH_Lock();
}