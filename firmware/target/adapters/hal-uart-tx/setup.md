# Set-up: hal-uart-tx

| | |
|---|---|
| Calls | 0 `HAL_UART_Transmit_DMA`, 1 `HAL_UART_AbortTransmit_IT`, 2 `HAL_UART_GetState` |
| Letters | C `HAL_UART_TxCpltCallback`, A `HAL_UART_AbortTransmitCpltCallback`, E `HAL_UART_ErrorCallback`, O `HAL_UART_RxCpltCallback`, `HAL_UART_AbortCpltCallback`, `HAL_UART_AbortReceiveCpltCallback` |
| Device | `USART3`, TX on PB10 (`GPIO_AF7_USART3`, push-pull, pull-up); DMA1 channel 2 with request 2; interrupts `USART3_IRQn` and `DMA1_Channel2_IRQn` |
| Settings | 8 data bits, no parity, 1 stop bit, no flow control, oversampling by 16, transmit only |
| Clock rate | The baud rate, by `HAL_UART_Init` |
