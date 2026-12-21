# Set-up: chibios-spi

| | |
|---|---|
| Calls | 0 `spiStartSend`, 1 `spiStopTransfer`, which is not asked for the number of frames that are left |
| Letters | C `data_cb`, E `error_cb` of the configuration |
| Device | `SPID2`, clock on PB10 (pull-down) and data out on PB15 (pull-up), both alternate function 5 at the highest speed; nothing is connected, no select line |
| Settings | Not circular, not a slave. `cr2` of the configuration is `SPI_CR2_DS_2 | SPI_CR2_DS_1 | SPI_CR2_DS_0`, 8 bits |
| Clock rate | `spiStop`, then `spiStart`, which returns `HAL_RET_SUCCESS`, with `cr1` of the configuration: `SPI_CR1_BR_2 | SPI_CR1_BR_1 | SPI_CR1_BR_0` for 312500, `SPI_CR1_BR_2 | SPI_CR1_BR_1` for 625000 |
