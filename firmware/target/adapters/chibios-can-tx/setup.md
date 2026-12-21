# Set-up: chibios-can-tx

| | |
|---|---|
| Calls | 0 `canTransmitTimeout` with `TIME_IMMEDIATE`, 1 `canTryAbortX` for each of the three mailboxes. In a callback and with interrupts masked `canTryTransmitI` takes the place of `canTransmitTimeout`; the adapter returns `MSG_TIMEOUT` if it says that the mailbox is full, else `MSG_OK` |
| Mailbox | The caller names the mailbox, 1 to 3. The adapter looks at the three in turn, beginning after the one that it used last, and takes the first whose last request the driver has told to have ended; if there is none, it takes the one after the one that it used last |
| Letters | C a flag in the lower 16 bits of `txempty_cb`, E a flag in its upper 16 bits, O `rxfull_cb` and `error_cb`. A flag means the request that its mailbox holds (`CAN_MAILBOX_TO_MASK`) |
| Device | `CAND1`, RX on PB8 and TX on PB9 (alternate function 9, highest speed, pull-up). The callbacks are members of the driver object |
| Settings | Data frames (`CANTxFrame`: `DLC`, `RTR`, `IDE`, `SID`, `data8`) with standard identifiers; a data unit is a byte. `mcr` of the configuration is `CAN_MCR_TXFP`, with which the mailboxes send in the order of the requests. One filter keeps every frame out: `canSTM32SetFilters(&CAND1, STM32_CAN_MAX_FILTERS, 1, &filter)` with `mode` 1, `scale` 1, `filter` and `assignment` 0 and both registers `0x7FFu << 21` |
| Clock rate | The bit rate: `canStop`, then `canStart`, which returns `HAL_RET_SUCCESS`, with `btr` of the configuration `CAN_BTR_LBKM | CAN_BTR_SJW(0) | CAN_BTR_TS2(1) | CAN_BTR_TS1(12) | CAN_BTR_BRP(STM32_PCLK1 / 16u / hz - 1u)` |
| Not made | Call 0 for a mailbox while another call 0 for the same mailbox runs |
