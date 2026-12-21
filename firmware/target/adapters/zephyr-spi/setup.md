# Set-up: zephyr-spi

| | |
|---|---|
| Calls | 0 `spi_transceive_cb`, transmit only |
| Letters | C the callback with a result of 0, E the callback with a result below 0 |
| Device | `DEVICE_DT_GET(DT_NODELABEL(spi2))`: SPI2, clock on PB10, data out on PB15; nothing is connected, no select line. The devicetree overlay sets up the pins |
| Settings | Controller, clock low at rest, data taken at the first edge, 8 bits, highest bit first |
| Clock rate | The SPI clock, in the configuration that each transfer takes |
