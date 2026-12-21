# Set-up: nuttx-timer

| | |
|---|---|
| Calls | 0 `ioctl` with `TCIOC_SETTIMEOUT`, 4 us for each data unit, and, if that succeeded, `ioctl` with `TCIOC_START`; 1 `ioctl` with `TCIOC_STOP`; 2 `ioctl` with `TCIOC_GETSTATUS`, for which the adapter returns 1 if the status has the flag `TCFLAGS_ACTIVE`, else 0. A failure of any of them returns the negated errno, by `driver_rc()` of the shared header |
| Letters | C the signal of the driver, `SIGUSR1` with a handler of `sigaction`. The adapter asks for it once, with `TCIOC_NOTIFICATION`, not periodic, for the calling task (`getpid()`) |
| Device | `/dev/timer0`: TIM2 at 1 MHz. The board code registers it and sets up the pin that shows it |
| Not made | Call 0 while a time runs: the documentation does not say what happens to it. A time runs from a start that the driver has accepted until its notification, or until a stop that the driver has accepted. Also any call while another call of the driver runs: `alone()` of the shared header |
| Clock rate | Fixed: `adapter_speed` only compares `hz` with 1000000 |
