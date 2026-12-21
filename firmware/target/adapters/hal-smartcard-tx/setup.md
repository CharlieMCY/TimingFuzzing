# Set-up: hal-smartcard-tx

| | |
|---|---|
| Calls | 0 `HAL_SMARTCARD_Transmit_DMA`, 1 `HAL_SMARTCARD_AbortTransmit_IT`, 2 `HAL_SMARTCARD_GetState` |
| Letters | C `HAL_SMARTCARD_TxCpltCallback`, A `HAL_SMARTCARD_AbortTransmitCpltCallback`, E `HAL_SMARTCARD_ErrorCallback`, O `HAL_SMARTCARD_RxCpltCallback`, `HAL_SMARTCARD_AbortCpltCallback`, `HAL_SMARTCARD_AbortReceiveCpltCallback` |
| Device | `USART3`, TX on PB10 (`GPIO_AF7_USART3`, open drain, pull-up); DMA1 channel 2 with request 2; interrupts `USART3_IRQn` and `DMA1_Channel2_IRQn` |
| Settings | 9 bits with even parity, 1.5 stop bits, transmit only, clock low at rest, data taken at the first edge, no clock for the last bit, one-bit sampling off, prescaler 10, NACK off, timeout off |
| Clock rate | The baud rate, by `HAL_SMARTCARD_Init` |
