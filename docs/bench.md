# Bench Record

What was run on the reference bench and what it printed. Each stage appends its commands, result locations and acceptance readings.

## Status

| Stage | Sections | State |
|---|---|---|
| 1 Environment and wiring | 1 to 5 | Sections 2 and 3 done. Sections 4 and 5 need the boards |
| 2 Two-board communication | 6, 7, first part of 8 | Not started |
| 3 Two-channel timing | 7.2, 8 (CAL and SKEW) | Not started |
| 4 Single transmit and decoding | 8, 10 | Not started |
| 5 Double transmit and timing | 8.3, 10.3 | Not started |
| 6 Automation | 10.5, 11, 12 | Not started |

## Reference bench

| Item | Value |
|---|---|
| Host OS | Ubuntu 22.04.5 LTS, kernel 5.15.0-125-generic |
| Architecture | aarch64 / arm64 |
| CPU cores, RAM | 4, 3.8 GiB (plus 3.8 GiB swap) |
| Python | 3.10.12 |
| Target board | Alientek Pandora STM32L475, revision to be recorded in Section 5 |
| Observer board | Alientek Apollo F767 or H743, to be recorded in Section 5 |

## Stage 1: Environment and wiring

### 2026-12-15, Section 2.1: tools

Before installation: every listed package was present except `cmake`, `gperf` and the meta-packages `python3-dev` and `python3-venv` (`python3.10-dev` and `python3.10-venv` were installed). The user was in `plugdev` but not in `dialout`. `sudo` needs a password, so the operator runs every `sudo` command.

The first full `sudo apt install` failed:

```text
The following packages have unmet dependencies:
 cmake : Depends: cmake-data (= 3.22.1-1ubuntu1) but 3.22.1-1ubuntu1.22.04.2 is to be installed
 python3-dev : Depends: python3 (= 3.10.6-1~22.04) but 3.10.6-1~22.04.1 is to be installed
 python3-venv : Depends: python3 (= 3.10.6-1~22.04) but 3.10.6-1~22.04.1 is to be installed
E: Unable to correct problems, you have held broken packages.
```

| Check | Result |
|---|---|
| `apt-cache policy cmake` | Candidate `3.22.1-1ubuntu1`, only from `ports.ubuntu.com jammy/main arm64` |
| `apt-cache policy cmake-data` | Candidate `3.22.1-1ubuntu1.22.04.2` from `archive.ubuntu.com jammy-updates/main amd64` |
| `apt-cache policy python3` | Installed `3.10.6-1~22.04.1`, offered by no configured source |
| `apt-cache policy python3-dev python3-venv` | Candidate `3.10.6-1~22.04` from arm64 `jammy-security` |
| `/etc/apt/sources.list` | arm64 `jammy` and `jammy-security` only |
| `/etc/apt/sources.list.d/amd64.list` | amd64 `jammy`, `jammy-updates`, `jammy-security`, `jammy-backports` |
| Foreign architectures | `amd64` |
| Holds, pins | No held packages; only the inactive Ubuntu Pro ESM pins |

Dry run without root, using a private copy of the package lists with arm64 `jammy-updates` added:

| Command | Simulated result |
|---|---|
| `apt-cache policy` | cmake and cmake-data `3.22.1-1ubuntu1.22.04.2`, python3-dev and python3-venv `3.10.6-1~22.04.1`, gperf `3.1-1build1` |
| Full Section 2.1 package list | 9 new, 26 upgraded (including systemd, udev, curl, git, ca-certificates), 0 removed |
| `cmake gperf python3-dev python3-venv` | 9 new, 0 upgraded, 0 removed |

The operator then ran:

```bash
echo 'deb [arch=arm64] http://ports.ubuntu.com/ubuntu-ports/ jammy-updates main restricted universe multiverse' \
  | sudo tee /etc/apt/sources.list.d/ports-jammy-updates.list
sudo apt update
sudo apt install --yes cmake gperf python3-dev python3-venv
cmake --version
sudo usermod -aG dialout,plugdev "$USER"
sudo install -m 0644 "$SDKHOST/share/openocd/contrib/60-openocd.rules" /etc/udev/rules.d/60-openocd.rules
sudo udevadm control --reload-rules
```

| Check | Result |
|---|---|
| Installed versions | cmake and cmake-data `3.22.1-1ubuntu1.22.04.2`, gperf `3.1-1build1`, python3-dev and python3-venv `3.10.6-1~22.04.1` |
| `cmake --version` | `cmake version 3.22.1` |
| `/etc/udev/rules.d/60-openocd.rules` | Installed, 11585 bytes |
| `/etc/group` | User listed in `dialout` and `plugdev`. Shells started before the next login still show the old groups |
| README check for the arm64 `jammy-updates` source | Prints the new line; printed nothing before the fix |

### 2026-12-15, Section 2.2: Python environment

- Repository created with `git init -b main` in the existing project directory, which already held the original build instructions.
- `.venv` created with Python 3.10.12; pip upgraded to 26.3.1; `West version: v1.5.0`; `command -v python` gives `.venv/bin/python` in the repository.
- `git check-ignore .work/downloads .venv/bin/python build/hello runs/example.jsonl configs/local.toml` printed all five paths.

### 2026-12-15, Section 2.3: environment

- `source ./env.sh` prints nothing and sets `WS=$LAB/.work/z1`, `OUT=$LAB/build`, `SDKHOST=$LAB/.work/zephyr-sdk-0.17.0/sysroots/aarch64-pokysdk-linux/usr`.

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
| gperf | Optional: `cmake/modules/FindHostTools.cmake` line 53, "gperf is an optional dependency" |

### 2026-12-15, Section 3.2: Zephyr SDK

| Check | Result |
|---|---|
| `zephyr-sdk-0.17.0_linux-aarch64_minimal.tar.xz` | 45016036 bytes, `sha256sum -c` OK |
| `toolchain_linux-aarch64_arm-zephyr-eabi.tar.xz` | 111842624 bytes, `sha256sum -c` OK |
| `./setup.sh -h`, first attempt | Stopped: "Zephyr SDK setup requires 'cmake' to be installed and available in the PATH." The host tools were installed with `./zephyr-sdk-aarch64-hosttools-standalone-0.9.sh -y -d .`, the command `setup.sh -h` runs |
| `./setup.sh -h`, after cmake was installed | "Installing host tools ... All done.", exit 0 |
| `file arm-zephyr-eabi-gcc` | `ELF 64-bit LSB executable, ARM aarch64` |
| GCC | `arm-zephyr-eabi-gcc (Zephyr SDK 0.17.0) 12.2.0`; `-dumpmachine` gives `arm-zephyr-eabi` |
| GDB | `GNU gdb (Zephyr SDK 0.17.0) 12.1`; `ldd` finds every shared library |
| OpenOCD | `Open On-Chip Debugger 0.11.0+dev-00728-gb6f95a16c-dirty (2024-10-20-06:23)` |
| Target scripts | `stm32l4x.cfg`, `stm32f7x.cfg`, `stm32h7x.cfg` present |
| udev rules file | Grants `plugdev` access to ST-LINK IDs `0483:3748`, `374b`, `374f`, `3752`, `3753` |

### 2026-12-15, Section 3.3: upstream samples

| Check | Result |
|---|---|
| Hello World build | Exit 0. FLASH 14956 B of 512 KB (2.85 %), RAM 4544 B of 96 KB (4.62 %). Matches the reference 14956 B |
| GPIO shell build | Exit 0, no warnings. FLASH 69536 B of 512 KB (13.26 %), RAM 16000 B of 96 KB (16.28 %). Matches the reference 69536 B |
| `arm-zephyr-eabi-size` | hello: text 14208, data 748, bss 4399. shell: text 68408, data 1128, bss 15498 |
| Shell options | `CONFIG_SHELL_BACKEND_SERIAL=y`, `CONFIG_GPIO_SHELL=y` |
| Devicetree | `zephyr,console` and `zephyr,shell-uart` = `&usart1` (`serial@40013800`); `gpiob: gpio@48000400` |
| SHA-256 `build/hello/zephyr/zephyr.elf` | `931f6b77429ebf3c605d5450b05dd97fc22ac2a81298c8d776908e36aa1f9bdd` |
| SHA-256 `build/shell/zephyr/zephyr.elf` | `b6698e5b5aa7137e4f659f0a215834e94de320a9dd058017f74b19d717439531` |
