# Set-up: zephyr-uart-tx

| | |
|---|---|
| Calls | 0 `uart_tx` without a timeout, 1 `uart_tx_abort` |
| Letters | D `UART_TX_DONE`, X `UART_TX_ABORTED`, O any other event |
| Device | `DEVICE_DT_GET(DT_NODELABEL(dut))`: USART3, TX on PB10, with DMA. The devicetree overlay sets up pins, DMA and interrupts |
| Settings | 8 data bits, no parity, 1 stop bit, no flow control |
| Clock rate | The baud rate, by `uart_configure` |
