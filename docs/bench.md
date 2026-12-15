# Bench Record

Current state of the reference bench. Each entry holds the latest result of its step.

## Status

| Stage | Sections | State |
|---|---|---|
| 1 Environment and wiring | 1 to 5 | Done |
| 2 Two-board communication | 6, 7, first part of 8 | Done: `docs/protocol.md`, observer `PING` and `PINS` (README Section 5.3), target `PING` and `MARK` (README Section 6) |
| 3 Two-channel timing | 7.2, 8 (CAL and SKEW) | Next: observer capture, target `CAL` and `SKEW` |
| 4 Single transmit and decoding | 8, 10 | Not started |
| 5 Double transmit and timing | 8.3, 10.3 | Not started |
| 6 Automation | 10.5, 11, 12 | Not started |

## Reference bench

| Item | Value |
|---|---|
| Host | Ubuntu 22.04.5 LTS, kernel 5.15.0-125-generic, VMware virtual machine, aarch64/arm64, 4 cores, 3.8 GiB RAM, Python 3.10.12 |
| Target board | Alientek Pandora, STM32L496VET6: DEV_ID `0x461`, Rev B, LQFP100, 512 KB dual-bank Flash, RDP level 0 |
| Target probe | On-board ST-LINK/V2-1, firmware V2J27M15, USB `0483:374b`, serial `0701061F3030161332303030` |
| Zephyr board | `pandora_stm32l496` in `boards/alientek/pandora_stm32l496` |
| Observer board | Alientek Apollo, STM32F767IGT6 (1 MB Flash, LQFP176): DEV_ID `0x451` from the ROM bootloader |
| Observer serial port | On-board CH340 USB-to-serial bridge, USB `1a86:7523`, no serial number; DTR and RTS drive reset and BOOT0 |

## Stage 1: Environment and wiring

### Section 2.1: tools

| Item | State |
|---|---|
| APT sources | arm64 `jammy` and `jammy-security` in `/etc/apt/sources.list`, arm64 `jammy-updates` in `/etc/apt/sources.list.d/ports-jammy-updates.list`, amd64 foreign architecture in `/etc/apt/sources.list.d/amd64.list` |
| Packages | Every package of the Section 2.1 list is installed. `cmake gperf python3-dev python3-venv` were installed on this bench with `sudo apt install --yes cmake gperf python3-dev python3-venv` |
| Versions | cmake `3.22.1-1ubuntu1.22.04.2`, gperf `3.1-1build1`, python3-dev and python3-venv `3.10.6-1~22.04.1`, ninja `1.10.1`, dtc `1.6.1`, ccache `4.5.1`, stm32flash `0.5+git20200914+2b0f078-1` |
| Groups | User in `dialout` and `plugdev` |
| ModemManager | 1.20.0, active. `configs/90-bench-serial.rules` is installed: both bench serial ports carry `ID_MM_DEVICE_IGNORE=1`, and ModemManager logged nothing when the boards were attached again (twice). Without the rule it probed both ports 2.5 s after they appeared (`couldn't check support for device ... not supported by any plugin`) |

### Section 2.2: Python environment

| Item | State |
|---|---|
| `.venv` | Python 3.10.12, pip 26.3.1, `West version: v1.5.0` |
| Ignored paths | `.work/`, `.venv/`, `build/`, `runs/`, `__pycache__/`, `*.pyc`, `configs/local.toml`, `configs/local.env` |

### Section 2.3: environment

| Item | State |
|---|---|
| `source ./env.sh` | Sets `WS=$LAB/.work/z1`, `OUT=$LAB/build`, `BOARD_ROOT=$LAB`, `SDKHOST=$LAB/.work/zephyr-sdk-0.17.0/sysroots/aarch64-pokysdk-linux/usr`, `OCD`, `OPENOCD_SCRIPTS`, `FIX`, `OLD`; loads `configs/local.env`; defines `tgt_ocd` (OpenOCD on the target probe, connecting under reset) and `obs_stm32flash` (`stm32flash` at 57600 baud on the observer's ROM bootloader) |

### Section 3.1: Zephyr sources

| Item | State |
|---|---|
| `fixed` | `ccf07d45b531ec54cd2fb1eead901c480eecf062` "driver: uart: stm32: Clear buffer length only in UART TC event", in `$WS/zephyr` |
| `before` | `56446ffbe80d449628219d3ebe1b4f213ab100f4` "boards: renesas: rzg3s_smarc: Add CAN support", in `$WS/zephyr-before` |
| Difference | `drivers/serial/uart_stm32.c` only: `before` clears `data->dma_tx.buffer_length` in `uart_stm32_dma_tx_cb()` (line 1535); `fixed` does not |
| Driver, `fixed` | `uart_stm32_isr` line 1278, `uart_stm32_dma_tx_cb` line 1516, `uart_stm32_async_tx` line 1612. `uart_stm32_async_tx()` returns `-EBUSY` while `data->dma_tx.buffer_length != 0` |
| `SDK_VERSION` | `0.17.0` |
| Modules | `cmsis d1b8b20b6278615b00e136374540eb1c00dcabe7`, `cmsis_6 783317a3072554acbac86cca2ff24928cbf98d30`, `hal_stm32 6e4716f8ac2c6e6159a958a836e1dcca06804456` |
| Python packages | Installed from `configs/python-versions.txt` (40 packages). A new virtual environment installed from it gives the same `pip freeze`. `pip check`: No broken requirements found |
| Observer headers | `core_cm7.h`, `stm32f767xx.h`, `stm32h743xx.h` present |

### Section 3.2: Zephyr SDK

| Item | State |
|---|---|
| Archives | `zephyr-sdk-0.17.0_linux-aarch64_minimal.tar.xz` (45016036 bytes) and `toolchain_linux-aarch64_arm-zephyr-eabi.tar.xz` (111842624 bytes), `sha256sum -c` OK |
| `./setup.sh -h` | "Installing host tools ... All done." |
| GCC | `arm-zephyr-eabi-gcc (Zephyr SDK 0.17.0) 12.2.0`, ARM aarch64 host binary, target `arm-zephyr-eabi` |
| GDB | `GNU gdb (Zephyr SDK 0.17.0) 12.1`, all shared libraries found |
| OpenOCD | `Open On-Chip Debugger 0.11.0+dev-00728-gb6f95a16c-dirty (2024-10-20-06:23)`; `stm32l4x.cfg`, `stm32f7x.cfg`, `stm32h7x.cfg` present |
| udev | `/etc/udev/rules.d/60-openocd.rules` from the SDK; `plugdev` access to ST-LINK IDs `0483:3748`, `374b`, `374f`, `3752`, `3753` |

### Section 3.3: target board definition and upstream samples

| Item | State |
|---|---|
| Board definition | `pandora_stm32l496`: SoC `stm32l496xx`, `stm32l496Xe.dtsi` (SRAM 256 KB + 64 KB, Flash 512 KB), pinctrl `stm32l496v(e-g)tx`, 80 MHz from the HSI PLL, console and shell on USART1 (PA9, PA10, 115200). OpenOCD runner (`support/openocd.cfg`) connects under reset: `srst_only srst_nogate connect_assert_srst`, 20 ms pulse, 100 ms delay. Derived from the Zephyr Pandora board files |
| `west boards --board-root "$LAB"` | Lists `pandora_stm32l496` |
| Hello World | FLASH 15136 B of 512 KB (2.89 %), RAM 4544 B of 256 KB (1.73 %) |
| GPIO shell | FLASH 69796 B of 512 KB (13.31 %), RAM 16000 B of 256 KB (6.10 %), no warnings |
| `arm-zephyr-eabi-size` | hello: text 14312, data 822, bss 4419. shell: text 68584, data 1202, bss 15522 |
| Configuration | `CONFIG_BOARD="pandora_stm32l496"`, `CONFIG_SOC_STM32L496XX=y`, `CONFIG_GPIO_SHELL=y`, `CONFIG_SHELL_BACKEND_SERIAL=y` |
| Devicetree | `model = "STM32L496 Pandora Development Board"`; `zephyr,console` and `zephyr,shell-uart` = `&usart1` (`serial@40013800`); `gpiob: gpio@48000400` |
| SHA-256 `build/hello/zephyr/zephyr.bin` | `68ba6e2d9022da02f904e34bd5ce42d1ada8ea99b6fc86d488f9446e02357fb4`, in `configs/firmware.sha256` |
| SHA-256 `build/shell/zephyr/zephyr.bin` | `a6ddaa686464b919a15c465462e3d7d648f94a28db5ff0c78f617fac7808a194`, in `configs/firmware.sha256` |
| Reproducibility | Rebuilt in a separate west workspace under `/tmp` (Zephyr, modules, board definition and build directories at other paths): same `zephyr.bin` and `zephyr.hex`. The ELF files differ: their debug information holds paths. `zephyr.bin` holds no absolute path (`CONFIG_BUILD_OUTPUT_STRIP_PATHS=y`) |

### Section 3.4: host tests

| Item | State |
|---|---|
| `python -m pytest -q tests` | 83 passed, 49 skipped (the board tests in `tests/test_hw_*.py`, Sections 4.2.3, 4.4, 5.3 and 6.2) |
| `firmware/common/proto.c` | Built for the host with gcc (`-Werror`, UndefinedBehaviorSanitizer) and called through ctypes (`tests/test_firmware_proto.py`, 42 tests): CRC check value `0x29B1` and the host CRC on 768 bytes; replies equal the host's `seal()`; unsigned and signed numbers in replies, including -2147483648; request fields; CR ignored; Ctrl+C drops a partial request and a receive error; empty lines get no reply; 96-byte limit; at most 8 fields; nine malformed requests (empty field, NUL, tab, DEL, byte 0xFF) give `UNKNOWN`; a byte with a receive error counts as data, and the request gives `RX_ERROR`, also when it is too long; numbers: range, leading zeros, overflow, sign and other characters |
| `host/serialport.py` | Tested on a pseudo-terminal: output that arrives right after opening is discarded; NUL and CR dropped from lines; unfinished line returned with the timeout; line over 4096 bytes rejected; lines before the match returned; a reply that arrives after a timeout is drained, and the next request gets its own reply; `cancel_line` sends Ctrl+C twice and discards the reply; a second open is refused |
| `env.sh` | `tests/test_env.py`: `obs_stm32flash` runs `stm32flash -b 57600 -i "$OBS_GPIO" <arguments> "$OBS"` |
| `host/protocol.py` | Tested on a pseudo-terminal: CRC-16 check value `0x29B1`; `O 1 f767 4000000` seals to `*E07F`; replies without a checksum, with lower-case digits, with a cut checksum, or with a lost byte or digit are rejected; `ERR` gives the round ID and reason; an unexpected reply is reported; a damaged reply raises, or with retries is sent again after Ctrl+C; `ERR 0 RX_ERROR` is sent again; a request that lost its LF is dropped with Ctrl+C and sent again; a reply without LF is drained |
| `host/wirecheck.py` | Tested with a model of the wires: correct wiring passes all six steps; swapped wires, touching wires and a missing wire each give their hint; the target pins become inputs again after an error. On a pseudo-terminal playing the Zephyr shell: echo lines are skipped and `gpio get` values read; a shell error is raised by the next `gpio get`; no reply raises |
| `host/openocd.py` | Tested with a stand-in executable: argument lists equal the target reset and target flash commands and `tgt_ocd` of `env.sh`; a probe without NRST connects with `reset_config none`; OpenOCD runs in its own session; a timeout sends SIGTERM, then SIGKILL when SIGTERM is ignored |

### Section 4.1: target board identification

| Item | State |
|---|---|
| `lsusb` | `ID 0483:374b STMicroelectronics ST-LINK/V2.1`; the whole device is passed through to the VM |
| Interfaces | `cdc_acm` (serial), vendor-specific (debug), `usb-storage` |
| `TGT` | `/dev/serial/by-id/usb-STMicroelectronics_STM32_STLink_0701061F3030161332303030-if02` → `/dev/ttyACM0` |
| `TGT_SN` | `0701061F3030161332303030`, equal to `iSerial` |
| `TGT_CFG` | `target/stm32l4x.cfg` |
| Access | `stty -F "$TGT" -a` works; `fuser` shows no user |
| `configs/local.env` | Holds `TGT`, `TGT_SN`, `TGT_CFG`; `OBS`, `OBS_GPIO` of Section 5.1; `CHIP`, `FAMILY`, `PART`, `DMA_RAM` of Section 5.2 |

### Section 4.2: chip ID, backup and host reset

| Item | State |
|---|---|
| OpenOCD connection | `STLINK V2J27M15 (API v2)`, target voltage 3.16 V, `Cortex-M4 r0p1 processor detected` |
| Debug connection after power-on | `DBGMCU_CR` is 0 after power-on, and a firmware that idles in WFI (the Zephyr idle thread) blocks memory access: a connection without reset fails (`examination failed`, `** Unable to reset target **`). A connection under reset works; `stm32l4x.cfg` then sets `DBGMCU_CR` to `0x7` (debug in Sleep, Stop and Standby), and sets it again after every OpenOCD reset, until the next power-on |
| Commands from the power-on state | After a power cycle with the GPIO shell, the connection without reset fails (`examination failed`) and the chip ID command reads `0x20006461`. With `DBGMCU_CR` cleared while Hello World idles, each target command succeeds: chip ID; backup (524288 bytes, the first 15136 equal `build/hello/zephyr/zephyr.bin`); restore of a `.bin` at `0x08000000` (`** Verified OK **`); target reset (one boot); target flash; GDB stop at `main`; Twister (Section 4.2.1) |
| `mdw 0xE0042000` | `0x20006461`: DEV_ID `0x461` (STM32L496), REV_ID `0x2000` (Rev B) |
| `flash probe 0` | `STM32L49/L4Axx - Rev B`, `RDP level 0 (0xAA)`, `flash size = 512kbytes`, `flash mode : dual-bank` |
| Flash size register `0x1FFF75E0` | `0x0200` (512 KB) |
| Package register `0x1FFF7500` | `0x02ff0002`: LQFP100 |
| Unique ID `0x1FFF7590` | `0x0018002e 0x41305005 0x20383857` |
| Factory firmware backup | `runs/pandora/factory-flash-20261215.bin`, 524288 bytes, SHA-256 `f0282804b2d0304eb7b292411606445ef924e8745142b77921457c1cc1ed6b9a` |
| Factory firmware | RT-Thread IoT Board demo: bootloader at `0x08000000`, application at `0x08010000`, RT-Thread 4.0.1 built Aug 30 2023 |
| Host reset | Target reset command (`tgt_ocd`: `srst_only srst_nogate connect_assert_srst`, 20 ms pulse, 100 ms delay): 0.16 s, one complete boot sequence on USART1 at 115200 |
| Reset cause | Hardware reset halted at the reset vector: `RCC_CSR = 0x04000600` (PINRSTF only, same as the RESET button). Software reset: `0x14000600` (SFTRSTF and PINRSTF). PC `0x0800019c` |
| Serial port | Output printed while the port is closed can arrive right after the port is opened. Two NUL bytes came before the boot line after a flash and reset |

### Section 4.2.1: Twister on the target

| Item | State |
|---|---|
| Run directory | `runs/pandora/20261215-143216`: `plan/` (dry run), `run/` (test). Started from the power-on debug state |
| Plan | `samples/hello_world/sample.basic.helloworld` on `pandora_stm32l496/stm32l496xx`, `"runnable":true`, device serial `$TGT`, west flash `--cmd-pre-init=adapter serial 0701061F3030161332303030` |
| Result | Exit code 0. "1 of 1 executed test configurations passed (100.00%), 0 built (not run), 0 failed, 0 errored, with no warnings in 11.94 seconds." `twister.json`: `"status":"passed"`. `twister.xml` written |
| Device output | `device.log`: target state `reset` after `init` (connection under reset), `wrote 15136 bytes from file .../zephyr.hex`. `handler.log`: `Hello World! pandora_stm32l496/stm32l496xx` |

### Section 4.2.2: manual flash

| Item | State |
|---|---|
| Target flash command | `build/hello/zephyr/zephyr.elf` through `tgt_ocd`, from the power-on debug state: `** Programming Finished **`, `** Verified OK **` |
| Target reset command | One boot per reset: `*** Booting Zephyr OS build ccf07d45b531 ***`, `Hello World! pandora_stm32l496/stm32l496xx` |

### Section 4.2.3: host checks on the target

| Item | State |
|---|---|
| `BENCH_HW=1 python -m pytest -q tests/test_hw_target.py` | 3 passed in 10.4 s, after flashing Hello World |
| `BENCH_HW=1 python -m pytest -q tests` | 132 passed in each of 8 consecutive runs, in 119 to 161 s. Each test module flashes the firmware it tests; afterwards the target runs `zephyr-uart-fixed` and the observer its firmware |
| One boot per reset | Three rounds of: reset with the port closed, open the port (held output discarded), reset. Each round: one boot line, none in the next second |
| OpenOCD server stop | `init` without `shutdown`, timeout 3 s: SIGTERM, `shutdown command invoked`, exit status -15 |
| Power-on debug state | `DBGMCU_CR` cleared while Hello World idles: the connection without reset fails; the target flash command (connection under reset) gives `** Verified OK **` |

### Section 4.3: GDB

| Item | State |
|---|---|
| GDB server | `tgt_ocd -c init -c 'reset halt'`, from the power-on debug state: `Listening on port 3333 for gdb connections` |
| `continue` | `Temporary breakpoint 1, main () at .../samples/hello_world/src/main.c:11` |
| `bt` | `#0  main () at .../samples/hello_world/src/main.c:11` |
| `info registers pc sp` | `pc 0x80001ac <main>`, `sp 0x20001180 <z_main_stack+1024>` |
| After the session | Target reset command: one boot, `Hello World! pandora_stm32l496/stm32l496xx` |
| OpenOCD signals | Started without a controlling terminal, OpenOCD ignores SIGINT; on SIGTERM it prints `shutdown command invoked` and exits. Ctrl+C in a terminal stops it |

### Section 4.4: GPIO shell

| Item | State |
|---|---|
| Target flash command | `build/shell/zephyr/zephyr.elf` through `tgt_ocd`, from the power-on debug state: `** Verified OK **` |
| Target reset command | Prompt `uart:~$` (the sample sets `CONFIG_BOOT_BANNER=n`) |
| `gpio devices` | `gpio@48000000 gpioa`, `gpio@48000400 gpiob`, `gpio@48000800 gpioc`, `gpio@48000c00 gpiod`, `gpio@48001000 gpioe`, `gpio@48001400 gpiof`, `gpio@48001800 gpiog`, `gpio@48001c00 gpioh`, `gpio@48002000 gpioi` |
| Partial input | After a power cycle before the ModemManager rule was installed (Section 2.1), the shell held `yy` with the cursor at the line start: its echo `y ESC[1D yy ESC[1D ESC[1D` arrived when the port was first opened, and the next `gpio devices` ran as `gpio devicesyy` and printed the `gpio` help. After a power cycle with the rule, nothing arrived at the first open and the first command, sent without Ctrl+C, ran unchanged. The writer of `yy` is not identified; the host sends Ctrl+C at every session start |
| `BENCH_HW=1 python -m pytest -q tests/test_hw_shell.py` | 2 passed in 7.6 s: the input `y ESC[D y ESC[D` spoils `gpio devices`; after `cancel_line` (Ctrl+C twice) `gpio devices` lists `gpiob` |

### Section 5.1: observer board identification

| Item | State |
|---|---|
| `lsusb` | `ID 1a86:7523 QinHeng Electronics CH340 serial converter` |
| `OBS` | `/dev/serial/by-id/usb-1a86_USB_Serial-if00-port0` → `/dev/ttyUSB0`, the only CH340 on the host. The `by-path` names follow the order in which the virtual machine attaches the devices: the CH340 moved from hub port 3.3 to 3.1 when it was attached before the ST-LINK |
| Access | `stty -F "$OBS" -a` works; `fuser` shows no user |
| Signal wires | Connected as in Section 1.3 |
| Power-on state | After a power cycle of both boards the bench firmware runs: nothing arrived at the first open, the first `PING`, sent without Ctrl+C, got `O 1 f767 4000000 *E07F`, and `PINS` gave `P 1 0` |
| DTR and RTS | DTR off with RTS on holds the MCU in reset with BOOT0 high. Releasing it to DTR on with RTS on starts the ROM bootloader; to DTR off with RTS off, or DTR on with RTS off, the application (10 of 10 each). DTR on with RTS on (an open port), both off (a closed port) and DTR on with RTS off keep the application running: no boot in 8 s each, the first starting at the port open |
| `OBS_GPIO` | `-dtr&rts,dtr,:-dtr&rts,-rts`, saved in `configs/local.env` |
| Factory application | Kept in the backup of Section 5.2. At 115200 8N1 prints `LCD ID:ffff`, `g_tpad_default_val:262` and three NAND lines (`total block num: 4096`, `good block num: 4096`, `valid block num: 3809`), the last 2.22 s after reset, then `in:3.7,ex:1.2,ex:0.0` every second. Every boot with the port settings unchanged (30 of 30) printed the last NAND line at 2.22 s. Of 20 boots with a settings change right after the reset, 2 printed it at 1.2 s and 2 not within 5 s (one stopped after the touch-key line) |

### Section 5.2: observer chip ID

| Item | State |
|---|---|
| `obs_stm32flash` | `Interface serial_posix: 57600 8E1`, `Version : 0x31`, `Device ID : 0x0451 (STM32F76xxx/77xxx)`, exit status 0; the application restarts. The same `stm32flash` command identified the chip and restarted the application in 10 of 10 runs |
| Bootloader baud rate | Clean sessions (sync, Get ID, Get) at 8E1: 115200, 12 of 20; 57600, 100 of 100; 38400, 100 of 100; 19200, 20 of 20. At 115200 the bootloader replies too fast: the high bits of its bytes are wrong |
| Bootloader commands | Get: protocol version 3.1, commands `00 01 02 11 21 31 44 63 73 82 92` |
| Bootloader Read Memory | Flash (`0x08000000`: `0x2007f2b0`, the factory application's initial stack pointer) and SRAM are readable; RCC, GPIOC and DBGMCU addresses get a NACK, so the pins are read through the observer firmware |
| Bootloader reads over USB | Every phase of each 256-byte Read Memory block is acknowledged, but USB transfers from the CH340 get lost (Section 5.3): of 3000 blocks, 15 arrived short (127 to 255 bytes) and none differed from the backup. `stm32flash` stops at such a block with `Failed to read memory at address ...`: one of four 1 MB reads completed, the others stopped after 86784, 676864 and 77824 bytes. A write checks each block (checksum and verify), so a failed flash is visible |
| Chip variables | `CHIP=f767 FAMILY=stm32f7xx PART=STM32F767xx DMA_RAM=0x20020000`, in `configs/local.env` |
| Factory firmware backup | `runs/apollo/factory-flash-20261215.bin`, 1048576 bytes, SHA-256 `832e9d003fac278f367a70fe00ed00d8003607ab16afd3c8fcad1d6ce9e2a289`, read in 236 s. 713476 bytes used, the rest erased; initial stack pointer `0x2007f2b0`, reset vector `0x08001a11`. Every used byte was read at least twice with the same result |

### Section 5.3: observer firmware

| Item | State |
|---|---|
| Source | `firmware/observer`: `link.ld`, `startup.S`, `board.c`, `board.h`, `main.c`, `build.sh`; line handling and reply checksums from `firmware/common/proto.c`. Requests `PING` and `PINS`. HSI 16 MHz, USART1 `BRR` 139 (115108 baud), polling, data cache off |
| Build | `firmware/observer/build.sh` (GCC 12.2.0, `-O2 -Werror`): text 2064, data 0, bss 148. `.isr_vector` at `0x08000000` (504 bytes: 16 core and 110 device vectors), `.dma` at `0x20020000` (empty), stack top `0x20010000`. No calls to `memcpy` or `memset` |
| SHA-256 `build/f767/observer.bin` | `d320ba09ae6f619534ce116cd37fe83999d03f582e060766db3e05544ed4dd96`, in `configs/observer.sha256`. A build from a copy at another path gives the same image |
| H743 build | Compiles with `CHIP=h743 FAMILY=stm32h7xx PART=STM32H743xx DMA_RAM=0x30000000`: 664-byte vector table (150 device vectors), `.dma` at `0x30000000`. Not run on hardware |
| Flash | `obs_stm32flash -w build/f767/observer.bin -v`: `Wrote and verified address 0x08000810 (100.00%) Done.`, 16.5 s. A write that stops with an error is visible; the tests write again, up to three times (`tests/hwboards.py`) |
| `BENCH_HW=1 python -m pytest -q tests/test_hw_observer.py tests/test_hw_lines.py -k observer` | 18 passed in 52.8 s, two writes included: `PING` gives `O 1 f767 4000000 *E07F` and `PINS` gives `P 1 0 *F150`, one line each; CR is ignored; a partial request spoils the next one, and Ctrl+C drops it without a reply; empty lines get no reply; a 96-byte request is read, 97 and 500 bytes give `TOO_LONG`; nine malformed or unknown requests give `UNKNOWN`; framing errors (bytes sent at 9600 baud) give `RX_ERROR` at the next LF, then normal replies; 50 requests sent at once cause overruns, answered only with `PING` replies and `RX_ERROR`, and replies are normal after Ctrl+C. The line handling tests are the same on the target (Section 6.2) |
| USB transfer loss | Lines of 3200 characters from a test build at 115200 8N1: 11 of 300 arrived with bytes missing, each gap starting at a multiple of 32 bytes (the CH340's USB packet size); twice exactly one byte was missing; two lost their LF. With reply checksums: of 500 lines, 489 intact, 9 rejected by the checksum, 2 without LF, none damaged and accepted. The ST-LINK serial port lost nothing in 200 outputs of 1930 bytes. Both devices sit on a 12 Mbit/s hub of the virtual machine's xHCI controller |

### Section 5.4: wiring check

| Item | State |
|---|---|
| `python -m host.wirecheck` | `wiring OK` in 1.4 s, with the GPIO shell on the target and the bench firmware on the observer: 5 of 5 runs, and again after a power cycle of both boards |
| Readings | Target read back and observer `PINS` equal in every step: `0 0`, `1 0`, `1 1`, `0 1`, `0 0` with PB10 and PB12 driven; `1 0` with both as inputs, where the target pins read the observer's pull-up on PC6 and pull-down on PC7 through the wires |

### Section 6.1: target firmware build

| Item | State |
|---|---|
| Source | `firmware/target/core`: `bench.c` (requests `PING` and `MARK`), `control.c` (USART1 by registers: PCLK2 80 MHz, `BRR` 694, 115274 baud, polling), `probe.h` (PB12 push-pull output, low at start, one `BSRR` write per edge); `firmware/common/proto.c`. `firmware/target/zephyr`: `CMakeLists.txt`, `prj.conf`, `app.overlay`, `src/main.c` |
| Devicetree | `usart1` disabled, `zephyr,console` and `zephyr,shell-uart` removed; `dma1` okay; `usart3` (label `dut`) okay: `pinctrl-0 = < &usart3_tx_pb10 >`, `current-speed = < 0x1c200 >`, `dmas = < &dma1 0x2 0x2 0x20440 >`, `dma-names = "tx"` |
| Configuration | `CONFIG_DMA_STM32_V2=y`, `CONFIG_UART_ASYNC_API=y`, `CONFIG_UART_USE_RUNTIME_CONFIGURE=y`, `CONFIG_DEBUG_INFO=y`; console, shell, log, printk, boot banner and PM off. No warnings |
| `zephyr-uart-fixed` | `$WS/zephyr` at `ccf07d45b531ec54cd2fb1eead901c480eecf062`, clean; driver `$WS/zephyr/drivers/serial/uart_stm32.c`. FLASH 21904 B (4.18 %), RAM 7488 B (2.86 %); text 20772, data 1132, bss 7053 |
| `zephyr-uart-before` | `$WS/zephyr-before` at `56446ffbe80d449628219d3ebe1b4f213ab100f4`, clean; driver `$WS/zephyr-before/drivers/serial/uart_stm32.c`, no path of `$WS/zephyr` in its compile commands. FLASH 21908 B (4.18 %); text 20776, data 1132, bss 7053 |
| SHA-256 `zephyr.bin` | fixed `4f5765016c83865727719d75ec8c9f0f3f4f285fe26310298f4c1d0b1f340389`, before `26daa1197e379ffba325da0eb29bb57e23705f3a109b88a10dd58a4fd843ed2a`, in `configs/target.sha256`. A build in another directory gives the same image |
| Difference | Of all symbols, only `uart_stm32_dma_tx_cb` differs in size: 0x5c bytes in fixed, 0x62 in before |

### Section 6.2: target firmware checks

| Item | State |
|---|---|
| Target flash command | `build/zephyr-uart-fixed/zephyr/zephyr.elf` through `tgt_ocd`: `** Verified OK **` |
| `PING` | `T 1 zephyr-uart-fixed 80000000 *13E8` with fixed, `T 1 zephyr-uart-before 80000000 *8EC2` with before |
| `MARK` | `MARK 1` and `MARK 0` give `OK *F952`; the observer's `PINS` then gives `P 1 1 *E171` and `P 1 0 *F150` |
| `BENCH_HW=1 python -m pytest -q tests/test_hw_target_firmware.py tests/test_hw_lines.py -k target` | 26 passed in 38.8 s with `zephyr-uart-fixed`, 26 passed in 38.9 s with `TGT_BUILD=zephyr-uart-before`: the line handling tests of Section 5.3; the marker follows `MARK 1` and `MARK 0` (three times) and keeps its level when the same `MARK` repeats; `MARK 2` and `MARK 4294967296` give `RANGE`, `MARK x`, `MARK -1`, `MARK 1 1` and `mark 1` give `UNKNOWN`, and none changes the marker; after the target reset command the marker is low and `PING` answers |
| Reset | The target port, opened right after a flash and reset, discarded `F 0x80 0x80 0x00`: bytes on the line before the firmware drives PA9. `host.serialport.Port` discards input at open; after a reset during a session the tests drain the port and send Ctrl+C before the next request |
| Target state | Runs `zephyr-uart-fixed`: PB10 is USART3 TX (idle high), PB12 a low output |
