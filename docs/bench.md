# Bench Record

Current state of the reference bench. Each entry holds the latest result of its step.

| Stage | README sections | State |
|---|---|---|
| Platform, installation and wiring | 1 | Done |
| Drivers, versions and images | 2 | Done: 17 drivers, 33 images |
| Contracts | 3 | Done: 17 contracts, written by a language model |
| Fuzzing | 4 | Done: one campaign per image, seed 1 |
| Audit | 5 | Done: 15 causes of alarms, 14 problems. Results in [findings.md](findings.md) |
| Observer board | [observer.md](observer.md) | Firmware and wiring done. Input capture not started |

## Section 1: platform, installation and wiring

| Item | State |
|---|---|
| Host | Ubuntu 22.04.5 LTS, kernel 5.15.0-125-generic, VMware virtual machine, aarch64, 4 cores, 3.8 GiB RAM, Python 3.10.12 |
| Board | Alientek Pandora, STM32L496VET6: DEV_ID `0x461`, Rev B, LQFP100, 512 KB dual-bank Flash, RDP level 0 |
| Probe | On-board ST-LINK/V2-1, firmware V2J27M15, USB `0483:374b`, serial `0701061F3030161332303030`, whole device passed through to the virtual machine |
| Packages | cmake `3.22.1-1ubuntu1.22.04.2`, ninja `1.10.1`, python3-dev and python3-venv `3.10.6-1~22.04.1`, stm32flash `0.5+git20200914+2b0f078-1` (observer only) |
| Python environment | 40 packages of `configs/python-versions.txt`, equal to `pip freeze` |
| Zephyr SDK 0.17.0 | Archives `sha256sum -c` OK; `arm-zephyr-eabi-gcc` 12.2.0; OpenOCD `0.11.0+dev-00728-gb6f95a16c-dirty` |
| `configs/90-bench-serial.rules` | Both serial ports carry `ID_MM_DEVICE_IGNORE=1`, and ModemManager 1.20.0 leaves them alone. Without the rule it writes to both ports 2.5 s after they appear |
| `TGT` | `/dev/serial/by-id/usb-STMicroelectronics_STM32_STLink_0701061F3030161332303030-if02` → `/dev/ttyACM0` |
| Zephyr board | `pandora_stm32l496` in `boards/alientek/pandora_stm32l496`, 80 MHz from the HSI PLL, derived from the Zephyr Pandora board files |
| Debug connection | Under reset. Without reset it fails after power-on while a firmware idles in WFI, because `DBGMCU_CR` is 0 then |
| Factory firmware | `runs/pandora/factory-flash-20261215.bin`, 524288 bytes, SHA-256 `f0282804b2d0304eb7b292411606445ef924e8745142b77921457c1cc1ed6b9a` (not in the repository) |
| Host tests | 196 passed, 61 skipped: the skipped ones need a board |
| Installation from the README | Repeated in an empty directory on 2026-12-17, without the board: SDK checksums OK, six sources unmodified, host tests without failures |
| Target tests | 38 passed in 40 s with the observer; 29 passed, 9 skipped in 22 s without it |
| Target serial port | Can stop taking data after hours of use. Unplugging and plugging in the USB cable restores it |

## Section 2: drivers, versions and images

| Item | State |
|---|---|
| Sources | Six trees at their commits, all files equal to the commits. The 16 Zephyr driver files and the three HAL files that differ from ST's release 1.13.5 equal fresh downloads from GitHub |
| HAL 1.13.5 | 25 of the 28 source files in use equal ST's tag `v1.13.5`. `hal_stm32` changes the other three: white space in `stm32l4xx_hal_irda.c` and `stm32l4xx_hal_qspi.c`, and an earlier parameter check in three receive functions of `stm32l4xx_hal_spi.c` that no adapter calls |
| Difference of `before` and `fixed` | `drivers/serial/uart_stm32.c` only: `before` clears `data->dma_tx.buffer_length` in `uart_stm32_dma_tx_cb()` |
| Images | 33 `.hex` files in `firmware/images`, 1.8 MB; FLASH 14420 to 23200 B, RAM 6976 to 15296 B, no build warnings. `firmware/images/build.sh` in the repeated installation: 33 times `same` |

## Section 3: contracts

| Item | State |
|---|---|
| Model | Claude Fable 5.2 (`claude-fable-5-2`), 2026-12-17, one new conversation for each driver |
| Values | 133 in 17 contracts: 90 with a quotation that stands in the documentation, 43 `null` |
| Contracts written by hand before | 124 of 133 values the same. Two of the other nine gave false alarms: the corrections below |
| Corrections | `hal-qspi-rx`, `reports`: 180 of 200 calm rounds with an alarm, corrected by the model. `hal-i2c-rx`, `reports`: found in the audit |
| Calm runs | 17 drivers, 200 rounds each, no alarm |

## Sections 4 and 5: fuzzing and audit

| Item | State |
|---|---|
| Method | `host/method.py`, `firmware/target/core/bench.c` and `firmware/target/core/adapter.h` unchanged since 2026-12-17 13:13, before all campaigns, except for one comment in `adapter.h`, two cases of the oracle (a stop whose `reports` is `null`, a stop documented to succeed with nothing open) and the removal of other ways to choose the moment. None of them changes an image or a result |
| `search`, seed 1 | 33 images with 7200 rounds each, about 3 minutes per image. Logs in `runs/drivers-2026-12-17` (not in the repository) |
| `python -m host.minimal` | 18 builds with HAL 1.13.6, 8000 rounds each, about 1 minute per build |

## Observer board

| Item | State |
|---|---|
| Board | Alientek Apollo, STM32F767IGT6 (1 MB Flash, LQFP176): device ID `0x0451` from the ROM bootloader |
| Serial port | On-board CH340 bridge, USB `1a86:7523`, no serial number; DTR and RTS drive reset and BOOT0. `OBS` is `/dev/serial/by-id/usb-1a86_USB_Serial-if00-port0` |
| Bootloader | Clean sessions: 100 of 100 at 57600 baud, 12 of 20 at 115200 |
| Factory firmware | `runs/apollo/factory-flash-20261215.bin`, 1048576 bytes, SHA-256 `832e9d003fac278f367a70fe00ed00d8003607ab16afd3c8fcad1d6ce9e2a289` (not in the repository) |
| Firmware | `build/f767/observer.bin`, SHA-256 in `configs/observer.sha256`; HSI 16 MHz, USART1 at 115108 baud. The H743 variant compiles and has not run |
| Serial transfers | The CH340 loses USB packets: 11 of 300 lines of 3200 characters arrived with bytes missing. The reply checksums catch every loss: of 500 lines, 489 intact, 11 rejected, none damaged and accepted |
| Wiring check | `wiring OK` in 5 of 5 runs and after a power cycle of both boards |
| Tests with both boards | 257 passed in 125 s |
