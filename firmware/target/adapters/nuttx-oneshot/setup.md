# Set-up: nuttx-oneshot

| | |
|---|---|
| Calls | 0 `ioctl` with `OSIOC_START`, 4 us for each data unit, 1 `ioctl` with `OSIOC_CANCEL`, for which the adapter returns 0 if time was left and 1 if none was left. A failure of either returns the negated errno, by `driver_rc()` of the shared header |
| Letters | C the signal of the driver, `SIGUSR1` with a handler of `sigaction`. The start gives it the buffer of the request as its value, so it names the request |
| Device | `/dev/oneshot0`: TIM2 at 1 MHz. The board code registers it and sets up the pin that shows it |
| Not made | Call 0 while a time runs: the documentation does not say what happens to it. A time runs from a start that the driver has accepted until its notification, or until a stop that the driver has accepted. Also any call while another call of the driver runs: `alone()` of the shared header |
| Clock rate | Fixed: `adapter_speed` only compares `hz` with 1000000 |
