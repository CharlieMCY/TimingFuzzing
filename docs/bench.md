# Bench Record

Current state of the reference bench. Each entry holds the latest result of its step.

| Stage | README sections | State |
|---|---|---|
| Platform, installation and wiring | 1 | Done for both boards |
| Drivers and sources | 2 | 26 drivers of eight frameworks (Zephyr, STM32Cube HAL, ChibiOS, CMSIS-Driver, RT-Thread, NuttX, RIOT, Mbed OS), each with an adapter and a decoder for its output. The sources are the heads of the repositories on 2026-12-24; the bench firmware is not yet built on them |
| Observer firmware | 2.4 | Built with Arm's GNU toolchain 15.2.Rel1 and flashed on 2026-12-24, written and verified. Not yet checked with a capture |
| Check of the bench | 2.5 | Not done on the present sources |
| Contracts | 3 | 26 contracts, written by a language model from the present sources on 2026-12-24, from the calls of each driver and its documentation alone; all pass the check. They name each notification as the documentation does. The adapters are older and still pass letters: they are to be written again before the oracle can use these contracts on a round |
| Comparison | 4 | Not run on the present sources |
| Audit | 5 | Not done |
| Minimal programs | 5.4 | All ten built and run on the present sources on 2026-12-24 |

## Section 1: platform, installation and wiring

| Item | State |
|---|---|
| Host | Ubuntu 22.04.5 LTS, kernel 5.15.0-125-generic, VMware virtual machine, aarch64, 4 cores, 3.8 GiB RAM |
| Board | Alientek Pandora, STM32L496VET6: DEV_ID `0x461`, Rev B, LQFP100, 512 KB dual-bank Flash, RDP level 0 |
| Probe | On-board ST-LINK/V2-1, firmware V2J27M15, USB `0483:374b`, serial `0701061F3030161332303030`, whole device passed through to the virtual machine |
| Packages | ninja `1.10.1`, stm32flash `0.5+git20200914+2b0f078-1` (observer only) |
| Python environment | Python 3.12.16 below `.work`, 53 packages of `configs/python-versions.txt`, equal to `pip freeze`, CMake 4.5.1 among them |
| Toolchain | Arm GNU Toolchain 15.2.Rel1, archive `sha256sum -c` OK: `arm-none-eabi-gcc` 15.2.1 with newlib. xPack OpenOCD `0.12.0+dev-02228-ge5888bda3` |
| `configs/90-bench-serial.rules` | Both serial ports carry `ID_MM_DEVICE_IGNORE=1`, and ModemManager 1.20.0 leaves them alone. Without the rule it writes to both ports 2.5 s after they appear |
| `TGT` | `/dev/serial/by-id/usb-STMicroelectronics_STM32_STLink_0701061F3030161332303030-if02` → `/dev/ttyACM0` |
| Zephyr board | `pandora_stm32l496` in `boards/alientek/pandora_stm32l496`, 80 MHz from the HSI PLL, derived from the Zephyr Pandora board files |
| Debug connection | Under reset. Without reset it fails after power-on while a firmware idles in WFI, because `DBGMCU_CR` is 0 then |
| Factory firmware | `runs/pandora/factory-flash-20261215.bin`, 524288 bytes, SHA-256 `f0282804b2d0304eb7b292411606445ef924e8745142b77921457c1cc1ed6b9a` (not in the repository) |
| Target serial port | Can stop taking data after hours of use. Unplugging and plugging in the USB cable restores it |

## Section 2: drivers and sources

| Item | State |
|---|---|
| Sources | The 24 lines of `firmware/sources.sh`: the heads of the repositories on 2026-12-24 at 05:14 UTC, the two CMSIS repositories at 05:30 UTC, and the commits that these heads name for their parts. All unmodified |
| Zephyr board | The node of the flash chip follows the binding of the present Zephyr (`size` in bits) |
| Build options added for the compiler | RT-Thread: the pointer type mismatch in `drv_tim.c`, an error since GCC 14, stays a warning. Zephyr: the toolchain variant `gnuarmemb`, with picolibc built from its module |

## Section 3: contracts

| Item | State |
|---|---|
| Model | Claude Opus 5.6 (`claude-opus-5-6`), reasoning effort `max`, 2026-12-24 |
| Program | Claude Code 2.1.357, one call for each driver by `contracts/generate.sh` (README Section 3.4): no tools, no settings, no MCP servers, no skills, empty folder |
| Runs | One for each of the 26 drivers; none repeated. In all 690501 tokens read and 254128 written, of which 242524 in reasoning; the longest call took 224 s |
| Kept | Inputs and replies in `runs/contracts/`, which is not tracked |

## Values taken from measurements

Measured on 2026-12-19 with the firmware of both boards of that day, on builds without a known problem.

| Value | Where | What it does | How it was measured | Fixed at |
|---|---|---|---|---|
| `DRIFT` | `host/wire.py` | A time between two marker edges is off by up to this part of its distance to the nearer one, because the oscillators of the two boards wander against each other | Each marker edge computed from its two neighbours and compared with the captured edge: 960 edges, 0.25 to 12 ms apart, at most 0.03 % off; within a round the ratio of the two clocks differs by up to 0.043 % | 0.1 % |
| `MARK` | `host/wire.py` | How far the time that the target notes for a call can be from its marker edge | Counted from the instructions between the edge and the note, with no interrupt between them (2 cycles at the rising edge, 4 at the falling one); in 1440 calls the marker was high 5.4 to 5.9 cycles longer than the call lasted | 5 CPU cycles |
| Margin | `Clock.margin` in `host/wire.py` | What a time from the observer can be off by: 2 ticks, `MARK`, and `DRIFT` times the distance to the nearest marker edge. Inside it the oracle decides nothing | 24480 frame starts of UART requests of 2 to 64 bytes against the bit clock of the target: none outside the margin, the largest at 31 % of it | 15 cycles at a marker edge, 0.1 % of the distance more |
| `EDGES` | `Observer` in `host/wire.py` | Edges in one reply of the observer. After a damaged reply the host asks for half as many, below 64 only if the same request fails again and again, and for twice as many after 200 good replies | Replies of each length read again and again, with two builds on all four processors of the host and without: during the builds 64 edges arrived whole 1824 of 1824 times, 96 edges were damaged 4 of 1298 times, 128 and more a quarter to a third of the times; without a build 256 edges arrived whole 2190 of 2190 times | 256, at least 64, doubled after 200 |
| Bus clock of the observer | `firmware/observer` | DMA stores each captured edge, and an edge that comes before the last one is stored is lost; when edges of several channels come together, the marker is stored first | UART frames at 0.92 to 5 MHz put the edges of the line 17.4 to 3.2 ticks apart: every edge was stored, also with a second call among the frames, in 1200 rounds of 64 bytes; a call right after a HAL transmit call makes the marker fall in the tick of the first start bit and rise 34 cycles later: no edge lost in 1000 rounds | 192 MHz from the 25 MHz crystal, the timers at 16 MHz |
| `lead` of `hal-irda-tx` | `configs/bench.json` | Where in a bit the pulse of a 0 begins | Captured line: a pulse is 3/16 of the bit time and begins 1/16 into the bit; with this, the complete callback comes 120 to 138 cycles after the end of the last frame at both speeds | 1/16 |
| `frame`, `clocks` and `speeds` of `hal-smartcard-tx` | `configs/bench.json` | Length of a frame and of a byte in bit times, and the clock rates | Captured line: frames follow each other after 12 bit times, and the last one takes 11.5. The line is open drain and rises 0.7 µs late: at 921600 Hz the frames cannot be read | Frame 11.5, a byte 12 bit times less 0.5 for the last, 57600 and 115200 Hz |
| `unit` and `clocks` of `hal-dma` and `zephyr-dma` | `configs/bench.json` | Length of one data unit of 64 words | Captured pin: a word takes 5 cycles, a unit 320; the first unit begins 1390 (Zephyr) or 110 to 160 (HAL) cycles after the entry of the call; a stopped transfer leaves the pin as it is | 320 CPU cycles |

## Observer board

| Item | State |
|---|---|
| Board | Alientek Apollo, STM32F767IGT6 (1 MB Flash, LQFP176): device ID `0x0451` from the ROM bootloader |
| Serial port | On-board CH340 bridge, USB `1a86:7523`, no serial number; DTR and RTS drive reset and BOOT0. `OBS` is `/dev/serial/by-id/usb-1a86_USB_Serial-if00-port0` |
| Bootloader | Clean sessions: 100 of 100 at 57600 baud, 12 of 20 at 115200 |
| Factory firmware | `runs/apollo/factory-flash-20261215.bin`, 1048576 bytes, SHA-256 `832e9d003fac278f367a70fe00ed00d8003607ab16afd3c8fcad1d6ce9e2a289` (not in the repository) |
| Firmware | `build/f767/observer.bin`, 4832 bytes, SHA-256 in `configs/observer.sha256`; system clock 192 MHz from the 25 MHz crystal, APB1 48 MHz, APB2 96 MHz; TIM3 and TIM4 count at 16 MHz, USART1 at 923077 baud for the 921600 of the host. Against the clock of the host the timers count at 16.00 MHz. The H743 variant compiles and has not run |
| Inputs | The board pulls PC8 and PC9 up: without a pull of the firmware both read 1 after they were low. PC6 and PC7 have no pull on the board |
| Serial transfers | The CH340 loses USB packets: 11 of 300 lines of 3200 characters arrived with bytes missing. The reply checksums catch every loss: of 500 lines, 489 intact, 11 rejected, none damaged and accepted |
| Wiring check | `wiring OK` for all four signal wires |
