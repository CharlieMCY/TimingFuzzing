# Bench Record

What was actually run on the reference bench and what it printed. Each stage of README Section 13 appends its commands, result locations and acceptance readings here.

## Reference bench

| Item | Value |
|---|---|
| Host OS | Ubuntu 22.04.5 LTS, kernel 5.15.0-125-generic |
| Architecture | aarch64 / arm64 |
| CPU cores, RAM | 4, 3.8 GiB (plus 3.8 GiB swap) |
| Python | 3.10.12 |
| Repository (`LAB`) | `$HOME/STMFuzzing` |
| Target board | Alientek Pandora STM32L475, revision to be recorded in Section 5.4 |
| Observer board | Alientek Apollo F767 or H743, to be recorded in Section 5.4 |

## Waiting for the operator

| Item | Why | README section |
|---|---|---|
| `sudo apt install` of the Section 2.1 package list (`cmake` and `gperf` are missing) | `setup.sh` and every Zephyr build need `cmake` | 2.1 |
| `sudo usermod -aG dialout,plugdev "$USER"`, then log out and back in | `dialout` is missing, so serial ports cannot be opened | 2.1 |
| Install `60-openocd.rules` into `/etc/udev/rules.d` and reload udev | OpenOCD needs USB access to the ST-LINK | 3.2 |

## Stage 1: Environment and wiring

### 2026-12-15, Section 2.1: tools

- Packages already installed: everything in the list except `cmake` and `gperf`.
- `python3-dev` and `python3-venv` are not installed as meta-packages, but `python3.10-dev` and `python3.10-venv` are, so `python3 -m venv` creates a venv with pip 22.0.2 and `Python.h` is present.
- `gperf` is optional in this Zephyr version: `cmake/modules/FindHostTools.cmake` line 53 says "gperf is an optional dependency".
- Groups: `plugdev` present, `dialout` missing.
- `sudo` requires a password, so all `sudo` commands are left to the operator.

### 2026-12-15, Section 2.2: repository

- `git init -b main` inside the existing `$HOME/STMFuzzing`, which already contained the original instructions.
- Directories created: `.work/downloads .work/z1 build runs firmware/target/src firmware/observer host tests configs docs`.
- `.venv` created with the system Python 3.10.12; pip upgraded to 26.3.1; `West version: v1.5.0`.
- `command -v python` gives `$LAB/.venv/bin/python`.
- `git check-ignore` printed all five paths.

### 2026-12-15, Section 2.3: environment

- `env.sh` written. Sourcing it prints nothing and sets `WS=$LAB/.work/z1`, `OUT=$LAB/build`, `SDKHOST=$LAB/.work/zephyr-sdk-0.17.0/sysroots/aarch64-pokysdk-linux/usr`.

### 2026-12-15, Section 3.1: Zephyr sources

| Check | Result |
|---|---|
| `git log -2` | `ccf07d45b531ec54cd2fb1eead901c480eecf062 driver: uart: stm32: Clear buffer length only in UART TC event`, `56446ffbe80d449628219d3ebe1b4f213ab100f4 boards: renesas: rzg3s_smarc: Add CAN support` |
| Changed files | `drivers/serial/uart_stm32.c` only |
| Diff | Removes `data->dma_tx.buffer_length = 0;` and one blank line before `irq_unlock(key);` in `uart_stm32_dma_tx_cb()` |
| `SDK_VERSION` | `0.17.0` |
| Worktrees | `$WS/zephyr` at `ccf07d45`, `$WS/zephyr-before` at `56446ffb` |
| `west topdir` | `$WS` |
| Modules | `cmsis d1b8b20b6278615b00e136374540eb1c00dcabe7`, `cmsis_6 783317a3072554acbac86cca2ff24928cbf98d30`, `hal_stm32 6e4716f8ac2c6e6159a958a836e1dcca06804456` |
| `pip check` | No broken requirements found |
| Frozen packages | 40 lines in `configs/python-versions.txt` |
| Board | `pandora_stm32l475`; console and shell on `&usart1` (`usart1_tx_pa9`, `usart1_rx_pa10`); `clock-frequency = <DT_FREQ_M(80)>` |
| Driver, `fixed` tree | `uart_stm32_isr` line 1278, `uart_stm32_dma_tx_cb` line 1516, `uart_stm32_async_tx` line 1612. `-EBUSY` is returned when `data->dma_tx.buffer_length != 0`; the length is cleared at lines 1172 and 1192 |
| Driver, `before` tree | Same, plus the early clear at line 1535 inside `uart_stm32_dma_tx_cb()` |
| Headers | `core_cm7.h`, `stm32f767xx.h`, `stm32h743xx.h` present |

### 2026-12-15, Section 3.2: Zephyr SDK

| Check | Result |
|---|---|
| `zephyr-sdk-0.17.0_linux-aarch64_minimal.tar.xz` | 45016036 bytes, `sha256sum -c` OK |
| `toolchain_linux-aarch64_arm-zephyr-eabi.tar.xz` | 111842624 bytes, `sha256sum -c` OK |
| `./setup.sh -h` | Stopped: "Zephyr SDK setup requires 'cmake' to be installed and available in the PATH." |
| Host tools | `./zephyr-sdk-aarch64-hosttools-standalone-0.9.sh -y -d .` (the command `setup.sh -h` runs) exited 0. Log in `.work/hosttools-install.log` |
| `file arm-zephyr-eabi-gcc` | `ELF 64-bit LSB executable, ARM aarch64` |
| GCC | `arm-zephyr-eabi-gcc (Zephyr SDK 0.17.0) 12.2.0`, `-dumpmachine` gives `arm-zephyr-eabi` |
| GDB | `GNU gdb (Zephyr SDK 0.17.0) 12.1`; `ldd` finds every shared library |
| OpenOCD | `Open On-Chip Debugger 0.11.0+dev-00728-gb6f95a16c-dirty (2024-10-20-06:23)` |
| Target scripts | `stm32l4x.cfg`, `stm32f7x.cfg`, `stm32h7x.cfg` present |
| udev rules | `60-openocd.rules` grants `plugdev` access to `0483:3748`, `374b`, `374f`, `3752`, `3753`. No OpenOCD or ST-LINK rules are installed on the system yet |

### Section 3.3: upstream samples

Pending: needs `cmake`.
