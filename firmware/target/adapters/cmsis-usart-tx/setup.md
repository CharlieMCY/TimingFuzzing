# Set-up: cmsis-usart-tx

| | |
|---|---|
| Calls | 0 `Send`, 1 `Control` with `ARM_USART_ABORT_SEND`, 2 `GetStatus`, for which the adapter returns the flag `tx_busy` |
| Letters | B `ARM_USART_EVENT_SEND_COMPLETE`, C `ARM_USART_EVENT_TX_COMPLETE`, O any other event. If one call of the callback brings B and C, B comes first |
| Device | `extern ARM_DRIVER_USART Driver_USART3`: USART3, TX on PB10. The build sets up pins, DMA and interrupts. The receiver stays off |
| Settings | Asynchronous, 8 data bits, no parity, 1 stop bit, no flow control. Full power |
| Clock rate | The baud rate, with the settings, by one call of `Control`; a second one switches the transmitter on |
