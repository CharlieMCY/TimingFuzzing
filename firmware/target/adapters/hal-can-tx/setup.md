# Set-up: hal-can-tx

| | |
|---|---|
| Calls | 0 `HAL_CAN_AddTxMessage`, 1 `HAL_CAN_AbortTxRequest` for all three mailboxes together, 2 `HAL_CAN_IsTxMessagePending` for all three mailboxes together |
| Letters | C the three callbacks `HAL_CAN_TxMailbox<n>CompleteCallback`, A the three callbacks `HAL_CAN_TxMailbox<n>AbortCallback`, E `HAL_CAN_ErrorCallback`. A callback for a mailbox means the request that this mailbox holds: the driver tells the mailbox of each request that it accepts |
| Device | `CAN1`, RX on PB8 and TX on PB9 (`GPIO_AF9_CAN1`, push-pull, pull-up); interrupt `CAN1_TX_IRQn` with `HAL_CAN_IRQHandler`, notification `CAN_IT_TX_MAILBOX_EMPTY` |
| Settings | Data frames with standard identifiers; a data unit is a byte. Loopback mode, written as `CAN_BTR_LBKM` because the build takes the name of the HAL away. Synchronisation jump 1, segments of 13 and 2 quanta, automatic retransmission on, every other option off but `TransmitFifoPriority`, with which the mailboxes send in the order of the requests |
| Clock rate | The bit rate: prescaler `HAL_RCC_GetPCLK1Freq() / 16 / hz`. `HAL_CAN_Stop` if the driver is in the state `HAL_CAN_STATE_LISTENING`, then `HAL_CAN_Init`, `HAL_CAN_Start` and `HAL_CAN_ActivateNotification` |
