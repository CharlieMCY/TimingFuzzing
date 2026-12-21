/* Board file of RT-Thread for the Alientek Pandora with an STM32L496VET6, after
 * bsp/stm32/stm32l496-st-nucleo of RT-Thread: 512 KB of flash, and 256 KB of RAM
 * at 0x20000000, which holds the heap after the data.
 */
#ifndef __BOARD_H__
#define __BOARD_H__

#include <stm32l4xx.h>

#ifdef __cplusplus
extern "C" {
#endif

#define STM32_FLASH_START_ADRESS       ((uint32_t)0x08000000)
#define STM32_FLASH_SIZE               (512 * 1024)
#define STM32_FLASH_END_ADDRESS        ((uint32_t)(STM32_FLASH_START_ADRESS + STM32_FLASH_SIZE))

#define STM32_SRAM1_SIZE               (256)
#define STM32_SRAM1_START              (0x20000000)
#define STM32_SRAM1_END                (STM32_SRAM1_START + STM32_SRAM1_SIZE * 1024)

extern int __bss_end;
#define HEAP_BEGIN                     ((void *)&__bss_end)
#define HEAP_END                       STM32_SRAM1_END

/* USART3 transmits through DMA1 channel 2 with request 2 (reference manual
 * RM0351, DMA1 requests for each channel). The table of the drivers for this
 * chip series, drivers/config/l4/dma_config.h, names no channel for it and takes
 * the one that the board names.
 */
#define UART3_TX_DMA_INSTANCE          DMA1_Channel2
#define UART3_TX_DMA_RCC               RCC_AHB1ENR_DMA1EN
#define UART3_TX_DMA_REQUEST           DMA_REQUEST_2
#define UART3_TX_DMA_IRQ               DMA1_Channel2_IRQn
#define UART3_DMA_TX_IRQHandler        DMA1_Channel2_IRQHandler

/* TIM2 as a timer device, in the form of drivers/config/l4/tim_config.h, which
 * has no entry for it.
 */
#define TIM2_CONFIG                                        \
    {                                                      \
       .tim_handle.Instance     = TIM2,                    \
       .tim_irqn                = TIM2_IRQn,               \
       .name                    = "timer2",                \
    }

void SystemClock_Config(void);

#ifdef __cplusplus
}
#endif

#endif
