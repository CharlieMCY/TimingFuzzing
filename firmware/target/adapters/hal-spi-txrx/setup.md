# Set-up: hal-spi-txrx

| | |
|---|---|
| Calls | 0 `HAL_SPI_TransmitReceive_DMA`, 1 `HAL_SPI_Abort_IT`, 2 `HAL_SPI_GetState` |
| Letters | C `HAL_SPI_TxRxCpltCallback`, A `HAL_SPI_AbortCpltCallback`, E `HAL_SPI_ErrorCallback`, O `HAL_SPI_TxCpltCallback`, `HAL_SPI_RxCpltCallback` |
| Device | `SPI2`, clock on PB10 (pull-down) and data out on PB15 (pull-up), both `GPIO_AF5_SPI2`, push-pull; nothing is connected, no select line; DMA1 channel 5 with request 1 for transmit; interrupts `SPI2_IRQn` and `DMA1_Channel5_IRQn`; DMA1 channel 4 with request 1 for receive, interrupt `DMA1_Channel4_IRQn` |
| Settings | Controller, two data lines, clock low at rest, data taken at the first edge, 8 bits, highest bit first, select by software, no TI mode, no CRC, no select pulse |
| Clock rate | `SPI_BAUDRATEPRESCALER_256` for 312500, `SPI_BAUDRATEPRESCALER_128` for 625000, by `HAL_SPI_Init` |
| Memory | All requests receive into one buffer of `ADAPTER_SIZE_MAX` bytes. Nobody reads it |
