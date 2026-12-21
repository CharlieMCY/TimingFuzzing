# Set-up: rtthread-uart-tx

| | |
|---|---|
| Calls | 0 `rt_device_write`, by `device_write()` of the shared header |
| Letters | C the callback of `rt_device_set_tx_complete`, which names the buffer, O the callback of `rt_device_set_rx_indicate` |
| Device | Device "uart3": USART3, TX on PB10. The adapter opens it with `RT_DEVICE_FLAG_DMA_TX` |
| Settings | `RT_SERIAL_CONFIG_DEFAULT` |
| Clock rate | The baud rate, in the configuration, by `rt_device_control` with `RT_DEVICE_CTRL_CONFIG` |
