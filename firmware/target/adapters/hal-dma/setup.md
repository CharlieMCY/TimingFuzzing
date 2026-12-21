# Set-up: hal-dma

| | |
|---|---|
| Calls | 0 `HAL_DMA_Start_IT`, 1 `HAL_DMA_Abort_IT`, 2 `HAL_DMA_GetState` |
| Letters | C `XferCpltCallback`, A `XferAbortCallback`, E `XferErrorCallback` of the handle |
| Device | DMA1 channel 1 with request 0, memory to memory, words of 32 bits, interrupt `DMA1_Channel1_IRQn`. In this direction the HAL takes the source for the side of the peripheral: `PeriphInc` is on, `MemInc` is off |
| On the pin | The words go to the register `GPIOB->BSRR`, whose address stays the same. A data unit is 64 words: its first word is `GPIO_BSRR_BS10`, its 33rd is `GPIO_BSRR_BR10`, the others are 0. So PB10, a push-pull output that starts low, goes up and down once for each unit |
| Clock rate | Fixed: `adapter_speed` only compares `hz` with `HAL_RCC_GetHCLKFreq()` |
