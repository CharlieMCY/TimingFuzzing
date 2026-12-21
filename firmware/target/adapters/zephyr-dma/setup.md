# Set-up: zephyr-dma

| | |
|---|---|
| Calls | 0 `dma_config` and, if that returned 0, `dma_start`; 1 `dma_stop`; 2 `dma_get_status`. Call 0 returns the value of `dma_config` if that is not 0, else the value of `dma_start`. Call 2 returns 1 if the status says `busy`, 0 if not, and a negative return value as it is |
| Letters | C the callback with `DMA_STATUS_COMPLETE`, E the callback with a status below 0, B the callback with any other status |
| Device | `DEVICE_DT_GET(DT_NODELABEL(dma1))`, channel 1: memory to memory, one block, words of 32 bits, bursts of one word |
| On the pin | The words go to the register `GPIOB->BSRR`, whose address stays the same. A data unit is 64 words: its first word is `GPIO_BSRR_BS10`, its 33rd is `GPIO_BSRR_BR10`, the others are 0. So PB10, a push-pull output that starts low, goes up and down once for each unit (`stm32_ll_bus.h`, `stm32_ll_gpio.h`) |
| Clock rate | Fixed: `adapter_speed` only compares `hz` with `SystemCoreClock` |
