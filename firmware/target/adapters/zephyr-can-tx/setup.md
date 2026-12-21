# Set-up: zephyr-can-tx

| | |
|---|---|
| Calls | 0 `can_send` without waiting for a mailbox, 1 `can_stop` and, if that returned 0, `can_start`. Call 1 returns the value of `can_stop` if that is not 0, else the value of `can_start` |
| Letters | C the callback with an error of 0, E the callback with an error below 0 |
| Device | `DEVICE_DT_GET(DT_NODELABEL(can1))`: CAN1, RX on PB8 and TX on PB9, in the mode `CAN_MODE_LOOPBACK`. The devicetree overlay sets up the pins |
| Settings | Data frames with standard identifiers; a data unit is a byte |
| Clock rate | The bit rate, by `can_set_bitrate` while the controller is stopped: `can_stop`, which may answer `-EALREADY`, before it and `can_start` after it |
