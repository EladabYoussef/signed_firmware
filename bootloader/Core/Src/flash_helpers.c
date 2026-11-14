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

void flash_erase_main_app(sectors_e sector) {
    HAL_FLASH_Unlock();

    FLASH_EraseInitTypeDef erase_init;
    uint32_t sector_error = 0;
    switch(sector) {
        case SECTOR_A:
            erase_init.TypeErase = FLASH_TYPEERASE_SECTORS;
            erase_init.Sector = REGION_A_START_SECTOR;
            erase_init.NbSectors = REGION_A_END_SECTOR - REGION_A_START_SECTOR + 1;
            erase_init.VoltageRange = FLASH_VOLTAGE_RANGE_3;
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

    if(HAL_FLASHEx_Erase(&erase_init, &sector_error) != HAL_OK) {
        //i will be adding error handling here later
        
        HAL_FLASH_Lock();
        return;
    }
    

    HAL_FLASH_Lock();
}

void flash_write_main_app(sectors_e sector, 
                          uint32_t address, 
                          const uint32_t *data, 
                          uint32_t length) {
    
    switch(sector) {
        case SECTOR_A:
            if(address < REGION_A_START_ADDRESS || address >= REGION_A_END_ADDRESS) {
                return;
            }
            break;
        case SECTOR_B:
            if(address < REGION_B_START_ADDRESS || address >= REGION_B_END_ADDRESS) {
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
    HAL_FLASH_Lock();
}