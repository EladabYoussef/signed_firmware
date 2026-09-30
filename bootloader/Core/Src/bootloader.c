    #include "bootloader.h"
    #include "stm32f407xx.h"
    #include <stdint.h>

    #define BOOTLOADER_SIZE (0X8000U)
    #define APP_BASE_ADDRESS (FLASH_BASE + BOOTLOADER_SIZE)

    void jump_to_application(void) {
        typedef void (*void_fn)(void);

        volatile uint32_t* reset_handler_add = (volatile uint32_t*)(APP_BASE_ADDRESS + 4U);
        void_fn reset_handler = (void_fn)(*reset_handler_add);
        uint32_t app_sp = *(volatile uint32_t*)APP_BASE_ADDRESS;    

        __disable_irq();
        SCB->VTOR = APP_BASE_ADDRESS;
        __set_MSP(app_sp);
        reset_handler();
    }