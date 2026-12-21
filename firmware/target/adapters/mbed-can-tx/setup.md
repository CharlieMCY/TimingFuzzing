# Set-up: mbed-can-tx

| | |
|---|---|
| Calls | 0 `RawCAN::write` |
| Letters | C the callback of `CAN::TxIrq` |
| Language | C++, in the file `adapter.cpp` |
| Device | `RawCAN` with RX on `PB_8` and TX on `PB_9` (CAN1), in the mode `CAN::LocalTest`. If several frames wait, the controller sends the one with the lowest identifier first |
| Settings | Data frames with standard identifiers; a data unit is a byte |
| Clock rate | The bit rate, by `frequency`, which returns 1 on success |
