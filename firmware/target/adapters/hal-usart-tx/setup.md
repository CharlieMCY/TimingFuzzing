# Set-up: hal-usart-tx

| | |
|---|---|
| Calls | 0 `HAL_USART_Transmit_DMA`, 1 `HAL_USART_Abort_IT`, 2 `HAL_USART_GetState` |
| Letters | C `HAL_USART_TxCpltCallback`, A `HAL_USART_AbortCpltCallback`, E `HAL_USART_ErrorCallback`, O `HAL_USART_RxCpltCallback`, `HAL_USART_TxRxCpltCallback` |
| Device | `USART3`, TX on PB10 (`GPIO_AF7_USART3`, push-pull, pull-up); DMA1 channel 2 with request 2; interrupts `USART3_IRQn` and `DMA1_Channel2_IRQn`. The clock output of this synchronous mode has no pin |
| Settings | 8 data bits, no parity, 1 stop bit, transmit only, clock low at rest, data taken at the first edge, no clock for the last bit |
| Clock rate | The baud rate, by `HAL_USART_Init` |
