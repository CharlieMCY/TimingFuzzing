# Set-up: hal-irda-tx

| | |
|---|---|
| Calls | 0 `HAL_IRDA_Transmit_DMA`, 1 `HAL_IRDA_AbortTransmit_IT`, 2 `HAL_IRDA_GetState` |
| Letters | C `HAL_IRDA_TxCpltCallback`, A `HAL_IRDA_AbortTransmitCpltCallback`, E `HAL_IRDA_ErrorCallback`, O `HAL_IRDA_RxCpltCallback`, `HAL_IRDA_AbortCpltCallback`, `HAL_IRDA_AbortReceiveCpltCallback` |
| Device | `USART3`, TX on PB10 (`GPIO_AF7_USART3`, push-pull, pull-down); DMA1 channel 2 with request 2; interrupts `USART3_IRQn` and `DMA1_Channel2_IRQn` |
| Settings | 8 data bits, no parity, transmit only, prescaler 1, normal power mode |
| Clock rate | The baud rate, by `HAL_IRDA_Init` |
