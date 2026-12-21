# Set-up: cmsis-spi

| | |
|---|---|
| Calls | 0 `Send`, 1 `Control` with `ARM_SPI_ABORT_TRANSFER`, 2 `GetStatus`, for which the adapter returns the flag `busy` |
| Letters | C `ARM_SPI_EVENT_TRANSFER_COMPLETE`, E `ARM_SPI_EVENT_DATA_LOST` or `ARM_SPI_EVENT_MODE_FAULT`, O any other event. If one call of the callback brings C and E, C comes first |
| Device | `extern ARM_DRIVER_SPI Driver_SPI2`: SPI2, clock on PB10, data out on PB15; nothing is connected, no slave select. The build sets up pins, DMA and interrupts |
| Settings | Master, `ARM_SPI_CPOL0_CPHA0`, 8 bits, highest bit first, `ARM_SPI_SS_MASTER_UNUSED`. Full power |
| Clock rate | The bus speed, with the settings, by one call of `Control` |
