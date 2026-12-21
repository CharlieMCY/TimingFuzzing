# Set-up: mbed-uart-tx

| | |
|---|---|
| Calls | 0 `SerialBase::write` with a callback for `SERIAL_EVENT_TX_COMPLETE`, 1 `SerialBase::abort_write` |
| Letters | C the event `SERIAL_EVENT_TX_COMPLETE`, O any other event |
| Language | C++, in the file `adapter.cpp` |
| Device | TX on `PB_10` (USART3), no receive pin. `SerialBase` has no public constructor, and the classes that Mbed OS derives from it do not pass these functions on: the adapter derives a class of its own that adds nothing |
| Settings | 8 data bits, no parity, 1 stop bit |
| Clock rate | The baud rate, by `baud` |
