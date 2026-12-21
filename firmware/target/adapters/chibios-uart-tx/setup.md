# Set-up: chibios-uart-tx

| | |
|---|---|
| Calls | 0 `uartStartSend`, 1 `uartStopSend`, for which the adapter returns `UART_ERR_NOT_ACTIVE` as it is and 0 for a number of frames |
| Letters | B `txend1_cb`, C `txend2_cb`, O `rxend_cb`, `rxchar_cb` and `rxerr_cb` of the configuration |
| Device | `UARTD3`: USART3, TX on PB10 (alternate function 7, highest speed, pull-up). The driver always switches the receiver on too: RX on PB11 (alternate function 7, pull-up), not connected |
| Settings | 8 data bits, no parity, 1 stop bit: every register field of the configuration is 0 |
| Clock rate | The baud rate, in `speed` of the configuration, by `uartStart`, which returns `HAL_RET_SUCCESS` |
