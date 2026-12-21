# Set-up: mbed-spi

| | |
|---|---|
| Calls | 0 `SPI::transfer` without a receive buffer, with a callback for `SPI_EVENT_ALL`, 1 `SPI::abort_all_transfers` |
| Letters | C the event `SPI_EVENT_COMPLETE`, E `SPI_EVENT_ERROR` or `SPI_EVENT_RX_OVERFLOW`, O any other event. If one call of the callback brings C and E, C comes first |
| Language | C++, in the file `adapter.cpp` |
| Device | Data out `PB_15`, data in `PB_14`, clock `PB_10` (SPI2); nothing is connected, no select line. Transfers by interrupts, which is what the class does if it is not asked for DMA. After the first call of `format`, which sets up the pins, `pin_mode(PB_15, PullUp)` puts a pull-up in the place of the pull-down of the driver |
| Settings | 8 bits, mode 0 |
| Clock rate | The SPI clock, by `frequency` |
