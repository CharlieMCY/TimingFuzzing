# STM32 Timing Fuzzing Bench

This tool finds timing problems in asynchronous STM32 peripheral drivers: a call starts a transfer and returns, and an interrupt reports the end later. Such a driver keeps the state of the hardware in software, and the two can differ in time. The tool makes the calls of a driver at chosen moments on the real chip, measures with a second board what the hardware does at these moments, and compares every return value and every callback with what the documentation of the driver promises for that hardware state.

| Part | Place |
|---|---|
| Method: state coverage, boundary mutation and oracle. The same for every driver | [host/method.py](host/method.py), described in [docs/method.md](docs/method.md) |
| Test case and record of a round. The same form for every driver | [docs/records.md](docs/records.md) |
| Observer board: the capture, and the decoders that read the data units of the record from it | [firmware/observer](firmware/observer), [host/wire.py](host/wire.py), described in [docs/observer.md](docs/observer.md) |
| Firmware core of the target. The same for every driver | [firmware/target/core](firmware/target/core) |
| Adapter: the calls and callbacks of one driver, in C, or in C++ for Mbed OS | [firmware/target/adapters](firmware/target/adapters) |
| Contract: what the values of a record mean for one driver, by its documentation, written by a language model | [contracts](contracts) |

Five methods run on the same bench and differ in what they know about the hardware and in how they use it (Section 4). The state of the reference bench is in [docs/bench.md](docs/bench.md).

State on 2026-12-24: the sources are the heads of the upstream repositories (Section 2.1), and all firmware is built with one compiler (Section 1.4). The minimal programs of Section 5.4 are built and run on these sources. The contracts are written from them (Section 3.4). The bench firmware and the adapters are not yet brought to them, and no comparison is recorded.

## 1. Platform, installation and wiring

### 1.1 Platform

| Part | Used here |
|---|---|
| Host | Ubuntu 22.04.5 LTS, ARM64, 12 GB of free disk space. Python 3.12 and CMake come with Section 1.4 |
| Target board | Alientek Pandora with STM32L496VET6 and on-board ST-LINK ([documentation](https://www.openedv.com/docs/boards/iot/zdyz_panduola.html)) |
| Observer board | Alientek Apollo with STM32F767 ([documentation](https://www.openedv.com/docs/boards/stm32/zdyz_stm32f767_apollo.html)). The observer firmware also builds for the Apollo with STM32H743 ([documentation](https://www.openedv.com/docs/boards/stm32/zdyz_stm32h743_apollo.html)); that variant has not run |
| Cables | Two USB data cables, five jumper wires of 10 to 15 cm |

### 1.2 Wiring

1. Power off both boards. Turn the Pandora with the two USB connectors pointing right.
2. On the Pandora, find the 2×2 header labelled TXD and RXD. Pin 1 is the square pad at the bottom right. Fit the two jumpers horizontally:

| Jumper | Connects |
|---|---|
| Top row, pin 3 to pin 2 | `UART1_RX` (PA10) to `STLINK_TX` |
| Bottom row, pin 4 to pin 1 | `UART1_TX` (PA9) to `STLINK_RX` |

3. Connect the two boards with the five wires:

| Signal | Pandora | Apollo |
|---|---|---|
| Output of the driver under test: USART3 TX, SPI2 clock, the output of TIM2, or the pin that a DMA transfer writes | J3-2, PB10 | PC6 |
| Marker, changes at each entry and return of a call | J3-3, PB12 | PC7 |
| SPI2 data | J3-17, PB15 | PC8 |
| CAN1 transmit | J3-12, PB9 | PC9 |
| Ground | J3-10, GND | GND |

   - **Pandora J3** runs along the top edge and has two rows of ten pins. In its inner row, pin 1 is the square pad at the right end. Counting to the left: PC4, PB10, PB12, PB14, PC2, PD13, PD15, PC7, PB8, GND. The outer row faces it pin by pin: PA4, PB11, PB13, PB15, PD12, PD14, PC6, PA8, PB9, 3V3. PB15 is the outer pin opposite PB14, and PB9 the outer pin opposite PB8. Leave the 3V3 pin next to PB9 unconnected.
   - **Apollo** pins are labelled PC6 to PC9. On older F767 base boards use connector P7: `DCMI_D0` to `DCMI_D3` are PC6 to PC9. On the H743, find the pins in the base-board schematic. Remove any expansion module that uses these pins, and leave the SD card slot empty: it shares PC8 and PC9.
   - **Apollo serial jumpers** connect the USB-to-serial bridge to USART1: RXD to PA9, TXD to PA10. Keep BOOT0 at the normal-boot position.

4. Connect the `ST_LINK` USB connector of the Pandora, next to its ON/OFF switch, and the USB-to-serial connector of the Apollo to the host. Switch both boards on. If Ubuntu runs in a virtual machine, attach the USB devices `STM32 STLink` and `USB Serial` to it.

Leave all other pins and the `USB_OTG` connector unconnected.

### 1.3 Packages

```bash
sudo apt update
sudo apt install --yes git curl wget ca-certificates xz-utils file build-essential ninja-build \
  libusb-1.0-0 usbutils stm32flash
sudo usermod -aG dialout,plugdev "$USER"         # then log out and log in again
```

The build of NuttX also needs `kconfig-frontends`. Install the Ubuntu package of that name with the others, or run `firmware/target/stacks/nuttx/tools.sh` after Section 1.4: it downloads the package and unpacks it into `.work/tools/nuttx` without installing it.

### 1.4 Python environment and toolchain

The head of Zephyr needs Python 3.12 and CMake 3.28, which Ubuntu 22.04 does not have. Both are installed below the repository.

1. Install Python 3.12 and create the environment. Open every terminal in the repository root and start it with `source ./env.sh`:

```bash
mkdir -p .work/downloads .work/z1 .work/python-3.12 build runs
cd .work/downloads
file="cpython-3.12.16+20261215-$(uname -m)-unknown-linux-gnu-install_only.tar.gz"
curl -fLO --retry 3 "https://github.com/astral-sh/python-build-standalone/releases/download/20261215/$file"
sha256sum "$file"                                # on ARM64: 71bdb4f0109369e12e46517eaf12b0b665164afa7742845e7bca9344ae66e7ae
tar -xzf "$file" -C ../python-3.12 --strip-components=1
cd ../..
.work/python-3.12/bin/python3 -m venv .venv
source ./env.sh
python -m pip install -r configs/python-versions.txt
cmake --version | head -n 1                      # cmake version 4.5.1
```

2. Install Arm's GNU toolchain 15.2.Rel1 and OpenOCD. All firmware of this repository is built with this compiler:

```bash
cd .work/downloads
file="arm-gnu-toolchain-15.2.rel1-$(uname -m)-arm-none-eabi.tar.xz"
for name in "$file" "$file.sha256asc"; do
  curl -fLO --retry 3 "https://developer.arm.com/-/media/Files/downloads/gnu/15.2.rel1/binrel/$name"
done
sha256sum -c "$file.sha256asc"                   # OK
tar -xJf "$file" -C "$LAB/.work"
file=xpack-openocd-0.12.0-7-linux-arm64.tar.gz
curl -fLO --retry 3 "https://github.com/xpack-dev-tools/openocd-xpack/releases/download/v0.12.0-7/$file"
sha256sum "$file"                                # db73a3ab91c556ecec2405a7e02d404b11139df6aba1031cad94a7e6766d06cc
tar -xzf "$file" -C "$LAB/.work"
cd "$LAB"
arm-none-eabi-gcc --version | head -n 1          # arm-none-eabi-gcc (Arm GNU Toolchain 15.2.Rel1 (Build arm-15.86)) 15.2.1 20251203
"$OCD" --version                                 # xPack Open On-Chip Debugger 0.12.0+dev-02228-ge5888bda3-dirty
```

The C library of this compiler is newlib. Zephyr builds its own C library, picolibc, from the source of Section 2.1.

### 1.5 Connect the target board

1. Allow access to the probe and the serial ports, then unplug both boards and plug them in again:

```bash
sudo install -m 0644 configs/90-bench-serial.rules "$OPENOCD/openocd/contrib/60-openocd.rules" /etc/udev/rules.d/
sudo udevadm control --reload-rules
```

2. Save the names of the port and the probe. `env.sh` loads them in every new terminal:

```bash
lsusb | grep 0483:374b                           # STMicroelectronics ST-LINK/V2.1
export TGT=$(ls /dev/serial/by-id/usb-STMicroelectronics_STM32_STLink_*-if02)
export TGT_SN=$(udevadm info --query=property --name="$TGT" | sed -n 's/^ID_SERIAL_SHORT=//p')
export TGT_CFG=target/stm32l4x.cfg
printf 'export TGT=%q\nexport TGT_SN=%q\nexport TGT_CFG=%q\n' "$TGT" "$TGT_SN" "$TGT_CFG" > configs/local.env
```

3. Check the connection. `tgt_ocd` runs OpenOCD on the probe:

```bash
tgt_ocd -c init -c 'reset halt' -c 'flash probe 0' -c 'reset run' -c shutdown    # STM32L49/L4Axx, 512kbytes
```

4. The tests overwrite the factory firmware. To keep a copy, and to write it back later:

```bash
mkdir -p runs/pandora
tgt_ocd -c init -c 'reset halt' -c "dump_image {$LAB/runs/pandora/factory-flash.bin} 0x08000000 0x80000" -c 'reset run' -c shutdown
tgt_ocd -c "program {$LAB/runs/pandora/factory-flash.bin} 0x08000000 verify reset exit"
```

### 1.6 Connect the observer board

The host flashes and resets the observer over its serial port, through the ROM bootloader.

```bash
lsusb -d 1a86:7523                               # one line: CH340 serial converter
```

Save the port and the chip. F767:

```bash
cat >> configs/local.env <<'EOF'
export OBS=/dev/serial/by-id/usb-1a86_USB_Serial-if00-port0 OBS_GPIO='-dtr&rts,dtr,:-dtr&rts,-rts'
export CHIP=f767 FAMILY=stm32f7xx PART=STM32F767xx DMA_RAM=0x20020000
EOF
source ./env.sh
obs_stm32flash                                   # Device ID    : 0x0451 (STM32F76xxx/77xxx)
```

For the H743 the second line is `export CHIP=h743 FAMILY=stm32h7xx PART=STM32H743xx DMA_RAM=0x30000000`, and the device ID is `0x0450`. To keep the factory firmware of the board first, see [docs/observer.md](docs/observer.md#factory-firmware).

### 1.7 Check the installation

```bash
python -m pytest -q tests                        # tests that need a board are skipped
```

At present five tests fail, `test_every_quotation_is_in_the_documentation` for the five Zephyr drivers: their contracts quote the documentation of earlier sources and are to be written again (Section 3.4).

## 2. Drivers under test

### 2.1 Sources

Every source is the head of its repository as it was read on 2026-12-24 at 05:14 UTC (the two CMSIS repositories at 05:30 UTC), or the commit that such a head names for one of its parts.

| Source | Branch | Commit |
|---|---|---|
| Zephyr 4.5.99 | main | [zephyrproject-rtos/zephyr at 5a8ad247](https://github.com/zephyrproject-rtos/zephyr/tree/5a8ad247450360f2059e88e2d2542eac74b53c87) |
| STM32Cube HAL for the STM32L4 as Zephyr ships it | the commit that Zephyr names | [zephyrproject-rtos/hal_stm32 at 33c37c1c](https://github.com/zephyrproject-rtos/hal_stm32/tree/33c37c1c6e7c69ab953c1ad9de764b84c27846a2/stm32cube/stm32l4xx) |
| picolibc, the C library that Zephyr builds from source | the commit that Zephyr names | [zephyrproject-rtos/picolibc at 01254932](https://github.com/zephyrproject-rtos/picolibc/tree/01254932e8e81085817ed61fd858648584ffe37c) |
| CMSIS core headers, two modules of Zephyr | the commits that Zephyr names | [zephyrproject-rtos/cmsis at 512cc7e8](https://github.com/zephyrproject-rtos/cmsis/tree/512cc7e895e8491696b61f7ba8066b4a182569b8), [zephyrproject-rtos/CMSIS_6 at 1c1840af](https://github.com/zephyrproject-rtos/CMSIS_6/tree/1c1840af7a7e757d6e2fec3ddb0e5ce0dfcc93c8) |
| STM32Cube HAL for the STM32L4, ST's own repository, for the CMSIS-Driver and for Section 5.4 | master | [STMicroelectronics/stm32l4xx-hal-driver at a369bff0](https://github.com/STMicroelectronics/stm32l4xx-hal-driver/tree/a369bff07f72ffa7cc06e7ae53f5a1c6519d11de) |
| CMSIS device files for the STM32L4, for the CMSIS-Driver and for Section 5.4 | master | [STMicroelectronics/cmsis-device-l4 at ca0bfa2b](https://github.com/STMicroelectronics/cmsis-device-l4/tree/ca0bfa2b8b68dc2994b27fba0a10dfd28d086ee1) |
| ChibiOS | master | [ChibiOS/ChibiOS at fd2e59c3](https://github.com/ChibiOS/ChibiOS/tree/fd2e59c34878b1ef93ef5358f11fb5cc830027ff) |
| CMSIS-Driver for STM32. It lies on ST's HAL above | main | [Open-CMSIS-Pack/CMSIS-Driver_STM32 at bf856305](https://github.com/Open-CMSIS-Pack/CMSIS-Driver_STM32/tree/bf8563054bb169d9c028ad5d8b9259c0056003d4) |
| CMSIS 6: the interface and its documentation for the CMSIS-Driver | main | [ARM-software/CMSIS_6 at 840f74e1](https://github.com/ARM-software/CMSIS_6/tree/840f74e17d601d0e3836faf2f054accddcd9c855) |
| RT-Thread | master | [RT-Thread/rt-thread at 2b9d73da](https://github.com/RT-Thread/rt-thread/tree/2b9d73da3cd85b2ba1cd50e116bfd4a8c5542595) |
| RT-Thread's package index, needed only to make its configuration again (`firmware/target/stacks/rtthread/config.sh`) | master | [RT-Thread/packages at f6284712](https://github.com/RT-Thread/packages/tree/f62847128c434b45b7b201791f0b91a849625386) |
| STM32Cube HAL for the STM32L4 as RT-Thread ships it | master | [RT-Thread-packages/stm32l4_hal_driver at e9518a30](https://github.com/RT-Thread-packages/stm32l4_hal_driver/tree/e9518a30bb3f0743e7f677dbd4bdf13b0635145c) |
| CMSIS device files for the STM32L4 as RT-Thread ships them | master | [RT-Thread-packages/stm32l4_cmsis_driver at 90bdfb66](https://github.com/RT-Thread-packages/stm32l4_cmsis_driver/tree/90bdfb667eb879813ee367596a9d6e6433ce6c1d) |
| CMSIS core headers as RT-Thread ships them | master | [RT-Thread-packages/CMSIS-Core at 39d8e01f](https://github.com/RT-Thread-packages/CMSIS-Core/tree/39d8e01f0be84b83a8f11d33756e82ce1ef07a84) |
| NuttX | master | [apache/nuttx at cd551311](https://github.com/apache/nuttx/tree/cd551311738d66e12082efa8053dac5788c3d63e) |
| NuttX applications, needed by the build of NuttX | master | [apache/nuttx-apps at 4a84de34](https://github.com/apache/nuttx-apps/tree/4a84de34013abf923406d01856cde6aad9934182) |
| RIOT | master | [RIOT-OS/RIOT at f295aa79](https://github.com/RIOT-OS/RIOT/tree/f295aa797db6c3155b0b90da12eeeb8dcfb1dc4b) |
| Chip headers and core headers | the commits that RIOT names | [STMicroelectronics/cmsis-device-l4 at 013bf0e4](https://github.com/STMicroelectronics/cmsis-device-l4/tree/013bf0e41256ffbc2b539676f2007d08b297a86a), [ARM-software/CMSIS_5 at 2b7495b8](https://github.com/ARM-software/CMSIS_5/tree/2b7495b8535bdcb306dac29b9ded4cfb679d7e5c) |
| Mbed OS, community fork | main | [mbed-ce/mbed-os at c0a18987](https://github.com/mbed-ce/mbed-os/tree/c0a189871ca60d257c8a5c5c1ecbfd519df0fd3b) |
| Three parts of Mbed OS | the commits that Mbed OS names | [ARM-software/CMSIS_6 at 6f0a58d0](https://github.com/ARM-software/CMSIS_6/tree/6f0a58d01aa9bd2feba212097f9afe7acd991d52), [ARM-software/CMSIS-RTX at ad98f97d](https://github.com/ARM-software/CMSIS-RTX/tree/ad98f97df50191d765ec8456b66784bd30bcab7e), [SEGGERMicro/RTT at 4d8feab3](https://github.com/SEGGERMicro/RTT/tree/4d8feab3150f86f37a9d323ddc88d6cdf5673072) |

Download all of them into `$WS` (`.work/z1`), 7 GB on disk. The script also checks that no file differs from its commit:

```bash
firmware/sources.sh                              # 24 lines that end in "unmodified"
```

The sources stay unmodified. A corrected driver is built from a copy.

### 2.2 Drivers

A driver has the same name everywhere: adapter, contract, builds and logs.

| Driver | Calls | Source file | Hardware | Decoder |
|---|---|---|---|---|
| `zephyr-uart-tx` | `uart_tx`, `uart_tx_abort` | [uart_stm32.c](https://github.com/zephyrproject-rtos/zephyr/blob/5a8ad247450360f2059e88e2d2542eac74b53c87/drivers/serial/uart_stm32.c) | USART3 TX on PB10 | `uart` |
| `zephyr-spi` | `spi_transceive_cb` | [spi_stm32.c](https://github.com/zephyrproject-rtos/zephyr/blob/5a8ad247450360f2059e88e2d2542eac74b53c87/drivers/spi/spi_stm32.c) | SPI2 on PB10, PB15 | `spi` |
| `zephyr-can-tx` | `can_send`, `can_stop` with `can_start` | [can_stm32_bxcan.c](https://github.com/zephyrproject-rtos/zephyr/blob/5a8ad247450360f2059e88e2d2542eac74b53c87/drivers/can/can_stm32_bxcan.c) | CAN1 in loopback, TX on PB9 | `can` |
| `zephyr-counter` | `counter_set_channel_alarm`, `counter_cancel_channel_alarm` | [counter_stm32_timer.c](https://github.com/zephyrproject-rtos/zephyr/blob/5a8ad247450360f2059e88e2d2542eac74b53c87/drivers/counter/counter_stm32_timer.c) | TIM2, output on PB10 | `during` |
| `zephyr-dma` | `dma_config` with `dma_start`, `dma_stop`, `dma_get_status` | [dma_stm32.c](https://github.com/zephyrproject-rtos/zephyr/blob/5a8ad247450360f2059e88e2d2542eac74b53c87/drivers/dma/dma_stm32.c) | DMA1, memory to the pin PB10 | `halves` |
| `hal-uart-tx` | `HAL_UART_Transmit_DMA`, `HAL_UART_AbortTransmit_IT`, `HAL_UART_GetState` | [stm32l4xx_hal_uart.c](https://github.com/zephyrproject-rtos/hal_stm32/blob/33c37c1c6e7c69ab953c1ad9de764b84c27846a2/stm32cube/stm32l4xx/drivers/src/stm32l4xx_hal_uart.c) | USART3 TX on PB10 | `uart` |
| `hal-usart-tx` | `HAL_USART_Transmit_DMA`, `HAL_USART_Abort_IT`, `HAL_USART_GetState` | [stm32l4xx_hal_usart.c](https://github.com/zephyrproject-rtos/hal_stm32/blob/33c37c1c6e7c69ab953c1ad9de764b84c27846a2/stm32cube/stm32l4xx/drivers/src/stm32l4xx_hal_usart.c) | USART3 TX on PB10 | `uart` |
| `hal-irda-tx` | `HAL_IRDA_Transmit_DMA`, `HAL_IRDA_AbortTransmit_IT`, `HAL_IRDA_GetState` | [stm32l4xx_hal_irda.c](https://github.com/zephyrproject-rtos/hal_stm32/blob/33c37c1c6e7c69ab953c1ad9de764b84c27846a2/stm32cube/stm32l4xx/drivers/src/stm32l4xx_hal_irda.c) | USART3 TX on PB10 | `irda` |
| `hal-smartcard-tx` | `HAL_SMARTCARD_Transmit_DMA`, `HAL_SMARTCARD_AbortTransmit_IT`, `HAL_SMARTCARD_GetState` | [stm32l4xx_hal_smartcard.c](https://github.com/zephyrproject-rtos/hal_stm32/blob/33c37c1c6e7c69ab953c1ad9de764b84c27846a2/stm32cube/stm32l4xx/drivers/src/stm32l4xx_hal_smartcard.c) | USART3 TX on PB10 | `uart` |
| `hal-spi-tx` | `HAL_SPI_Transmit_DMA`, `HAL_SPI_Abort_IT`, `HAL_SPI_GetState` | [stm32l4xx_hal_spi.c](https://github.com/zephyrproject-rtos/hal_stm32/blob/33c37c1c6e7c69ab953c1ad9de764b84c27846a2/stm32cube/stm32l4xx/drivers/src/stm32l4xx_hal_spi.c) | SPI2 on PB10, PB15 | `spi` |
| `hal-spi-txrx` | `HAL_SPI_TransmitReceive_DMA`, `HAL_SPI_Abort_IT`, `HAL_SPI_GetState` | [stm32l4xx_hal_spi.c](https://github.com/zephyrproject-rtos/hal_stm32/blob/33c37c1c6e7c69ab953c1ad9de764b84c27846a2/stm32cube/stm32l4xx/drivers/src/stm32l4xx_hal_spi.c) | SPI2 on PB10, PB15 | `spi` |
| `hal-can-tx` | `HAL_CAN_AddTxMessage`, `HAL_CAN_AbortTxRequest`, `HAL_CAN_IsTxMessagePending` | [stm32l4xx_hal_can.c](https://github.com/zephyrproject-rtos/hal_stm32/blob/33c37c1c6e7c69ab953c1ad9de764b84c27846a2/stm32cube/stm32l4xx/drivers/src/stm32l4xx_hal_can.c) | CAN1 in loopback, TX on PB9 | `can` |
| `hal-dma` | `HAL_DMA_Start_IT`, `HAL_DMA_Abort_IT`, `HAL_DMA_GetState` | [stm32l4xx_hal_dma.c](https://github.com/zephyrproject-rtos/hal_stm32/blob/33c37c1c6e7c69ab953c1ad9de764b84c27846a2/stm32cube/stm32l4xx/drivers/src/stm32l4xx_hal_dma.c) | DMA1, memory to the pin PB10 | `halves` |
| `chibios-spi` | `spiStartSend`, `spiStopTransfer`; in a callback and with interrupts masked `spiStartSendI`, `spiStopTransferI` | [hal_spi_v2.inc](https://github.com/ChibiOS/ChibiOS/blob/fd2e59c34878b1ef93ef5358f11fb5cc830027ff/os/hal/src/hal_spi_v2.inc), [hal_spi_v2_lld.c](https://github.com/ChibiOS/ChibiOS/blob/fd2e59c34878b1ef93ef5358f11fb5cc830027ff/os/hal/ports/STM32/LLD/SPIv2/hal_spi_v2_lld.c) | SPI2 on PB10, PB15 | `spi` |
| `chibios-uart-tx` | `uartStartSend`, `uartStopSend`; in a callback and with interrupts masked `uartStartSendI`, `uartStopSendI` | [hal_uart.c](https://github.com/ChibiOS/ChibiOS/blob/fd2e59c34878b1ef93ef5358f11fb5cc830027ff/os/hal/src/hal_uart.c), [hal_uart_lld.c](https://github.com/ChibiOS/ChibiOS/blob/fd2e59c34878b1ef93ef5358f11fb5cc830027ff/os/hal/ports/STM32/LLD/USARTv2/hal_uart_lld.c) | USART3 TX on PB10 | `uart` |
| `chibios-can-tx` | `canTransmitTimeout`, `canTryAbortX`; in a callback and with interrupts masked `canTryTransmitI` | [hal_can.c](https://github.com/ChibiOS/ChibiOS/blob/fd2e59c34878b1ef93ef5358f11fb5cc830027ff/os/hal/src/hal_can.c), [hal_can_lld.c](https://github.com/ChibiOS/ChibiOS/blob/fd2e59c34878b1ef93ef5358f11fb5cc830027ff/os/hal/ports/STM32/LLD/CANv1/hal_can_lld.c) | CAN1 in loopback, TX on PB9 | `can` |
| `cmsis-spi` | `ARM_SPI_Send`, `ARM_SPI_Control` with `ARM_SPI_ABORT_TRANSFER`, `ARM_SPI_GetStatus` | [SPI_STM32.c](https://github.com/Open-CMSIS-Pack/CMSIS-Driver_STM32/blob/bf8563054bb169d9c028ad5d8b9259c0056003d4/Drivers/SPI_STM32.c) | SPI2 on PB10, PB15 | `spi` |
| `cmsis-usart-tx` | `ARM_USART_Send`, `ARM_USART_Control` with `ARM_USART_ABORT_SEND`, `ARM_USART_GetStatus` | [USART_STM32.c](https://github.com/Open-CMSIS-Pack/CMSIS-Driver_STM32/blob/bf8563054bb169d9c028ad5d8b9259c0056003d4/Drivers/USART_STM32.c) | USART3 TX on PB10 | `uart` |
| `rtthread-uart-tx` | `rt_device_write` on a serial device opened for DMA transmission | [dev_serial.c](https://github.com/RT-Thread/rt-thread/blob/2b9d73da3cd85b2ba1cd50e116bfd4a8c5542595/components/drivers/serial/dev_serial.c), [drv_usart.c](https://github.com/RT-Thread/rt-thread/blob/2b9d73da3cd85b2ba1cd50e116bfd4a8c5542595/bsp/stm32/libraries/HAL_Drivers/drivers/drv_usart.c) | USART3 TX on PB10 | `uart` |
| `nuttx-timer` | `ioctl` with `TCIOC_SETTIMEOUT` and `TCIOC_START`, `TCIOC_STOP`, `TCIOC_GETSTATUS` on `/dev/timer0` | [timer.c](https://github.com/apache/nuttx/blob/cd551311738d66e12082efa8053dac5788c3d63e/drivers/timers/timer.c), [stm32_tim_lowerhalf.c](https://github.com/apache/nuttx/blob/cd551311738d66e12082efa8053dac5788c3d63e/arch/arm/src/common/stm32/stm32_tim_lowerhalf.c) | TIM2, output on PB10 | `during` |
| `nuttx-oneshot` | `ioctl` with `OSIOC_START`, `OSIOC_CANCEL` on `/dev/oneshot0` | [oneshot.c](https://github.com/apache/nuttx/blob/cd551311738d66e12082efa8053dac5788c3d63e/drivers/timers/oneshot.c), [stm32_oneshot.c](https://github.com/apache/nuttx/blob/cd551311738d66e12082efa8053dac5788c3d63e/arch/arm/src/common/stm32/stm32_oneshot.c) | TIM2, output on PB10 | `during` |
| `riot-can-tx` | `send`, `abort` of a CAN device | [classiccan.c](https://github.com/RIOT-OS/RIOT/blob/f295aa797db6c3155b0b90da12eeeb8dcfb1dc4b/cpu/stm32/periph/classiccan.c) | CAN1 in loopback, TX on PB9 | `can` |
| `riot-timer` | `timer_set`, `timer_clear` | [timer.c](https://github.com/RIOT-OS/RIOT/blob/f295aa797db6c3155b0b90da12eeeb8dcfb1dc4b/cpu/stm32/periph/timer.c) | TIM2, output on PB10 | `during` |
| `mbed-uart-tx` | `SerialBase::write`, `SerialBase::abort_write` | [SerialBase.cpp](https://github.com/mbed-ce/mbed-os/blob/c0a189871ca60d257c8a5c5c1ecbfd519df0fd3b/drivers/source/SerialBase.cpp), [serial_device.c](https://github.com/mbed-ce/mbed-os/blob/c0a189871ca60d257c8a5c5c1ecbfd519df0fd3b/targets/TARGET_STM/TARGET_STM32L4/serial_device.c) | USART3 TX on PB10 | `uart` |
| `mbed-spi` | `SPI::transfer`, `SPI::abort_all_transfers` | [SPI.cpp](https://github.com/mbed-ce/mbed-os/blob/c0a189871ca60d257c8a5c5c1ecbfd519df0fd3b/drivers/source/SPI.cpp), [stm_spi_api.c](https://github.com/mbed-ce/mbed-os/blob/c0a189871ca60d257c8a5c5c1ecbfd519df0fd3b/targets/TARGET_STM/stm_spi_api.c) | SPI2 on PB10, PB15 | `spi` |
| `mbed-can-tx` | `RawCAN::write` | [CAN.cpp](https://github.com/mbed-ce/mbed-os/blob/c0a189871ca60d257c8a5c5c1ecbfd519df0fd3b/drivers/source/CAN.cpp), [can_api.c](https://github.com/mbed-ce/mbed-os/blob/c0a189871ca60d257c8a5c5c1ecbfd519df0fd3b/targets/TARGET_STM/can_api.c) | CAN1 in loopback, TX on PB9 | `can` |

The `zephyr-` and `hal-` drivers are built inside Zephyr. A driver of another framework is built with that framework's own start-up code and build, from `firmware/target/stacks/<framework>`: ChibiOS as its HAL without a kernel; the CMSIS-Driver on ST's HAL and ST's start-up code, as a program that STM32CubeMX generates; RT-Thread with its kernel, its serial framework and its STM32 driver on the HAL that RT-Thread ships, built by its own `scons` (the first build installs it into `.work/tools/rtthread`); NuttX as a flat build with a board directory of its own and the bench core as its application (its build needs `kconfig-frontends`, Section 1.3); RIOT by its own `make`, in a linked copy of its tree, because its build writes into the tree; Mbed OS by its own CMake files and its configuration tool (the first build installs the Python packages of that tool into `.work/tools/mbed`). Of NuttX only the timer devices are tested: its serial, SPI and CAN interfaces give the caller no notification of the end of a transfer.

The decoder reads the output of the driver in the capture of the observer (`signal` in Section 3.1).

### 2.3 Firmware images

```bash
firmware/target/build.sh <driver> <version label>
firmware/target/build.sh <driver> <version label>.p1 <patch>...
```

The version label is a name of your choice for the build, of lower-case letters, digits and dots; this document uses `head`. A patch has paths below `$WS` and changes a copy of the sources.

The image is `$OUT/<driver>-<version>/zephyr/zephyr.hex`, and `$OUT/<driver>-<version>/image.hex` for a driver of another framework. The commands of Section 4 take it from there, or from `firmware/images` if there is no such build. That folder is for the images of a recorded comparison, with their checksums in `configs/target.sha256`; `firmware/images/build.sh` builds each of them again and compares. None is recorded now.

### 2.4 Observer firmware

```bash
firmware/observer/build.sh
sha256sum -c configs/observer.sha256             # build/f767/observer.bin: OK
obs_stm32flash -w "$OUT/$CHIP/observer.bin" -v   # ... (100.00%) Done.
```

If flashing stops with an error, run it again.

### 2.5 Check the bench

The tests flash both boards and leave `zephyr-uart-tx-head` on the target:

```bash
BENCH_HW=1 python -m pytest -q tests/test_hw_lines.py tests/test_hw_observer.py tests/test_hw_target_firmware.py tests/test_hw_capture.py    # no failures
```

If the capture tests fail, check the wires one by one: [docs/observer.md](docs/observer.md#wiring-check).

## 3. Contracts

### 3.1 Structure

The contract of a driver is the file `contracts/<driver>.json`. It holds what the values of a record mean for this driver ([docs/records.md](docs/records.md)), by its documentation. This is `contracts/zephyr-uart-tx.json`:

```json
{
  "calls": [
    {
      "name": "uart_tx",
      "type": "start",
      "ok": 0,
      "full": -16,
      "quotes": {
        "ok": "@return 0 on success, negative errno value on failure.",
        "full": "@retval -EBUSY There is already an ongoing transfer."
      }
    },
    {
      "name": "uart_tx_abort",
      "type": "stop",
      "ok": 0,
      "idle": -14,
      "reports": "request",
      "quotes": {
        "ok": "@return 0 on success, negative errno value on failure.",
        "idle": "@retval -EFAULT There is no active transmission.",
        "reports": "#UART_TX_ABORTED event will be generated with amount of data sent."
      }
    }
  ],
  "whole": ["UART_TX_DONE"],
  "cut": ["UART_TX_ABORTED"],
  "taken": null,
  "flushed": null,
  "capacity": 1,
  "quotes": {
    "whole": "If whole buffer was transmitted #UART_TX_DONE is generated.",
    "cut": "Transmitting aborted due to timeout or uart_tx_abort call ... UART_TX_ABORTED",
    "capacity": "@retval -EBUSY There is already an ongoing transfer."
  }
}
```

Each field gives the meaning of a value of the record at one stage of the life of a request ([docs/method.md](docs/method.md#the-life-of-a-request)): a call is accepted (1), its data goes onto the line (2), it ends (3), and the driver tells the caller (4).

| Field | Meaning | Stage |
|---|---|---|
| `calls` | The calls of the driver, as `contracts/drivers.json` lists them | All |
| `type` | `start`: the call opens a request, for example a transfer. `stop`: it ends the open requests early. `query`: it asks whether a request is open | 1 and 3 |
| `ok` | Return value that accepts the call | 1 and 3 |
| `full` | Start: return value when no more request fits | 1 |
| `capacity` | Number of requests that can be open at the same time | 1 |
| `idle` | Stop: return value when no request is open. Query: return value that says the same | 3 |
| `busy` | Query: return value that says that a request is open | Between 1 and 4 |
| `reports` | Stop: what tells the caller that the requests have ended. `request`: one notification for each open request. `stop`: one notification for each stop. `return`: the return of the call | 3 and 4 |
| `whole`, `cut` | Notifications that mean "all data was transferred" and "ended early", each by its name in the documentation | 4 |
| `taken` | Notifications that mean "the driver has taken all data of the request": the caller may go on, and the data may still be on its way out of the device. `null` if there is none | 4 |
| `flushed` | Notifications that mean "the device has transferred everything it was given". They end no request. `null` if there is none | 4 |
| `quotes` | The text of the documentation that states each value | |

`null` means that the documentation leaves the value open. The oracle then judges nothing that needs it: with `full` `null` an accepted start is never wrong, with `idle` `null` an accepted stop; with `capacity` `null` only a start that is refused while no request is in work; with `reports` `null` it tries the three values. A notification that stands in none of `whole`, `taken` and `flushed` counts as an early end, also when `cut` is `null`.

[contracts/drivers.json](contracts/drivers.json) records for each driver the calls that are tested (`calls`) and where its documentation is (`documentation`): the files that the language model reads, below `$WS`.

### 3.2 Files for the language model

| File | Content |
|---|---|
| [contracts/prompt.md](contracts/prompt.md) | The task (Section 3.3). The same for every driver |
| `calls` of the driver in [contracts/drivers.json](contracts/drivers.json) | Which calls the contract is about |
| Zephyr drivers: `zephyr/include/zephyr/drivers/<api>.h` | Documentation of the driver interface: `uart.h`, `spi.h`, `can.h`, `counter.h` or `dma.h` |
| HAL drivers: `src/stm32l4xx_hal_<module>.c` | Documentation of the functions and callbacks |
| HAL drivers: `include/stm32l4xx_hal_def.h` | Status codes |
| HAL drivers but `hal-can-tx`: `include/stm32l4xx_hal_<module>.h` | The types, states and macros of the module |
| ChibiOS drivers: `chibios/os/hal/dox/hal_<module>.dox`, `src/hal_<module>.c` or `.inc`, `include/hal_<module>.h`; for the UART and for CAN also `ports/STM32/LLD/<device>/hal_<module>_lld.h`, for CAN `osal/os-less/ARMCMx/osal.h` | Documentation of the module with its state diagram, of the functions and of the callbacks; the settings and types of the STM32 port |
| CMSIS-Driver: `cmsis/cmsis-6/CMSIS/Documentation/Doxygen/Driver/src/Driver_<interface>.c` and `Driver_Common.c`, `CMSIS/Driver/Include/Driver_<interface>.h` and `Driver_Common.h` | Documentation of the interface, of its events and of the status codes |
| RT-Thread: `rtthread/documentation/6.components/device-driver/uart/uart.md`, `components/drivers/core/device.c`, `components/drivers/include/drivers/dev_serial.h` | The manual page of the device, the documentation of the device calls and of the framework |
| NuttX: `nuttx/Documentation/os/drivers/character/timers/oneshot.rst` or `timer.rst`, `include/nuttx/timers/oneshot.h` or `timer.h` | The manual page of the timer and the documentation of its commands |
| RIOT: `riot/drivers/include/can/candev.h` and `riot/cpu/stm32/include/candev_stm32.h`, or `riot/drivers/include/periph/timer.h` | Documentation of the functions and the events |
| Mbed OS: `mbed/drivers/include/drivers/<class>.h` and `mbed/hal/include/hal/<device>_api.h` | Documentation of the classes, of the events and of the device functions below |

The documentation comes with the sources of Section 2.1 and lies below `$WS`, the HAL files in `modules/hal/stm32/stm32cube/stm32l4xx/drivers`. `contracts/drivers.json` holds the exact paths of each driver.

`python -m host.contracts prompt <driver>` joins all files into one text. Of a C file it leaves out the function bodies, and of a `.c` file also the internal (static) functions: the model sees the comments and declarations that a caller can read, not the functions behind them. Macros stay as they are, and so do the bodies inside a C++ class, so the headers bring some code with them: 22 of the 50 C files of the 27 drivers keep a macro of several lines or such a body. A file that is no C file, such as a manual page, goes in as a whole.

### 3.3 Prompt

````markdown
# Task

Write the contract of one driver interface: what its documentation promises to the caller. A test bench calls the driver at chosen moments on the real chip and compares every return value and every notification with this contract.

Below you find the calls that the contract is about, and the documentation of the driver: its manual page, or its header or source file without the code.

# Rules

1. Take every value from the documentation. Do not use anything you know about this driver or about drivers in general.
2. Write `null` if no sentence of the documentation states the value for this call. That a code, a state or a name exists states nothing about a start or a stop. For a query the description of each value that it can return states what that value says. Only the `ok` of a start and of a stop is always needed: if nothing else is said, it is the success code of the return type.
3. Give a quotation for every value that is not `null`: the shortest text that shows the value to a reader, copied exactly from the documentation. Join two passages with ` ... `.

# Terms

- Request: the work that the driver does after a call has returned. It is open from the call that accepts it until the driver reports its end.
- Start: a call that opens a request.
- Stop: a call that ends the open requests early.
- Query: a call that asks whether a request is open. It changes nothing.
- Notification: a callback or an event by which the driver tells the caller something about a request.

# Names

A call is named in one of these forms:

| Form | The call |
|---|---|
| `f` | The function `f` |
| `f(X)` | The function `f` with the command `X` |
| `f: v` | The function `f`, of whose result the bench takes the field or flag `v` |

A notification is named by its identifier in the documentation: the callback function, the type of the callback, or the event. If one callback tells different things by a number that it passes, add the condition to the name: `name == 0`, `name != 0`, `name < 0`, `name > 0`, or `name & 1` for a bit that is set, with the number of the documentation in place of `0` or `1`.

# Return values

The bench sees one number for each call:

| The call | The number |
|---|---|
| Returns a status code | That code |
| Returns nothing | 0 |
| Tells success by a number that is no status code, such as the bytes it has taken or the number of a mailbox | 0 for success, a failure as it is returned |
| Returns -1 and gives the reason in `errno` | The negated `errno` |
| Is named `f: v` | 1 if `v` is set, 0 if not |

Write a return value as this number, for example `-16` for `-EBUSY`.

# Fields

| Field | Value |
|---|---|
| `calls` | One entry for each call of the list below, in the same order |
| `name` | The call, as the list names it |
| `type` | `"start"`, `"stop"` or `"query"` |
| `ok` | Start and stop: return value that accepts the call |
| `full` | Start: return value when the driver can take no more requests |
| `busy` | Query: return value that says that a request is open |
| `idle` | Stop: return value when no request is open. Query: return value that says that no request is open |
| `reports` | Stop: how the caller learns that the requests have ended. `"request"`: one notification for each request that was open. `"stop"`: one notification for each accepted stop, also when no request was open. `"return"`: no notification, the requests have ended when the call returns |
| `whole` | Notifications that mean: all data of a request was transferred |
| `cut` | Notifications that mean: a request ended early, because it was stopped or failed |
| `taken` | Notifications that mean: the driver has taken all data of a request and the caller may go on, while the data may still be on its way out of the device |
| `flushed` | Notifications that mean: the device has finished transferring everything it was given. Such a notification ends no request |
| `capacity` | Number of requests that can be open at the same time |

Each of `whole`, `cut`, `taken` and `flushed` is a list of names, or `null`. Put a notification into the one of them whose meaning its documentation states, and into none if it means none of this.

# Answer

Answer with one JSON object and nothing else. This is the form, for an invented driver with the calls `tape_write`, `tape_cancel` and `tape_state`:

```json
{
  "calls": [
    {"name": "tape_write", "type": "start", "ok": 0, "full": -11,
     "quotes": {"ok": "@retval 0 Writing has started.", "full": "@retval -EAGAIN The tape is still busy."}},
    {"name": "tape_cancel", "type": "stop", "ok": 0, "idle": null, "reports": "return",
     "quotes": {"ok": "@retval 0 The block is dropped.", "reports": "The tape has stopped when the function returns."}},
    {"name": "tape_state", "type": "query", "busy": 2, "idle": 1,
     "quotes": {"busy": "TAPE_MOVES = 2: a block is being written.", "idle": "TAPE_RESTS = 1: ready for the next block."}}
  ],
  "whole": ["TAPE_DONE"], "cut": ["TAPE_FAILED"], "taken": null, "flushed": null, "capacity": 1,
  "quotes": {"whole": "TAPE_DONE: the block is on the tape.", "cut": "TAPE_FAILED: writing ended early.", "capacity": "The tape takes one block at a time."}
}
```
````

The adapter and the documentation follow, each under its own heading.

### 3.4 Generate and check a contract

1. Let the model write the contract:

```bash
CLAUDE=<the program of Claude Code> contracts/generate.sh hal-usart-tx
```

[contracts/generate.sh](contracts/generate.sh) writes the input with `python -m host.contracts prompt hal-usart-tx` and gives it to the model in one call of Claude Code, from an empty folder. Each driver is a new conversation:

```bash
claude -p --model claude-opus-5-6 --effort max --tools "" --system-prompt "" --setting-sources "" \
    --strict-mcp-config --disable-slash-commands --no-session-persistence --output-format json < prompt.txt
```

| Part of the call | Effect |
|---|---|
| `--model`, `--effort` | The model and how much it reasons. Claude Code has no option for a temperature or a seed, so two runs can give two answers |
| `--tools ""` | No tools: the model can read no file and nothing from the web |
| `--system-prompt ""` | Not the system prompt of Claude Code. The program still tells the model that it is an agent of the Claude Agent SDK, the folder, the platform, the date, the name of the model and the e-mail address of the account |
| `--setting-sources ""`, `--strict-mcp-config`, `--disable-slash-commands` | No settings and so no hooks or plugins, no MCP servers, no skills |
| `--no-session-persistence` | The conversation is not stored |
| The empty folder | No project instructions and no memory of a project |

The answer becomes `contracts/hal-usart-tx.json` as it came. The input and the whole reply of the program, with the model and its token counts, stay in `runs/contracts/`.

2. Check the answer: its calls, the names of its notifications, a quotation for every value, and that every quotation stands in the documentation:

```bash
python -m host.contracts check hal-usart-tx      # hal-usart-tx: ok
```

The contract is used as the model wrote it, without a review by a person. An alarm that comes from a mistake of the contract or of the adapter is counted as a false alarm in the audit (Section 5.3).

The contracts of the 26 drivers were written so by Claude Opus 5.6 (`claude-opus-5-6`) on 2026-12-24, with Claude Code 2.1.357 and one run of `contracts/generate.sh` for each driver. Every answer passed the check as it came.

### 3.5 Generate an adapter

A language model writes the adapter too. The input has four parts:

| Part | Content |
|---|---|
| [firmware/target/adapters/prompt.md](firmware/target/adapters/prompt.md) | The task: how an adapter has to be written. The same for every driver |
| `firmware/target/adapters/<driver>/setup.md` | The facts of this driver on this board: the calls, the letter of each callback, pins, settings, and the calls that are not made because the documentation does not say what they do |
| [adapter.h](firmware/target/core/adapter.h) and the header that the adapters of a framework share, if it has one | The interface of the bench |
| The documentation of the driver | As in Section 3.2 |

```bash
python -m host.contracts adapter hal-usart-tx > runs/prompt.txt
```

The bench makes every call in every place: in the main program, with interrupts masked and in a callback. Whether a call may be made in a place is for the model to decide when it writes the adapter: where the documentation forbids it, the adapter does not make the call and returns `REFUSED`.

Give `runs/prompt.txt` to the model in a new conversation, with no other file and no web access, and save the answer as `firmware/target/adapters/hal-usart-tx/adapter.c`. If it does not compile, send the message of the compiler in the same conversation. An adapter that does not keep to the task is generated again with the same prompt.

The adapters of the 26 drivers were written so by Claude Opus 5.5 (`claude-opus-5-5`) on 2026-12-20, each in one new conversation with the prompt of this repository; every one of them compiled as it came.

## 4. Run the comparison

Five methods test the same driver ([docs/method.md](docs/method.md#comparison-of-five-methods)). Each is its own code with its own evidence, and no method uses what another one found:

| `--method` | The next case | The round is judged by | Observer |
|---|---|---|---|
| `random` | Random | Return values and callbacks | No |
| `theoretical` | Random, with one call placed by the timing computed from clock rate and size | The computed timing, return values and callbacks | No |
| `observation` | Random, the same cases as `random` | The capture of the observer, return values and callbacks | Yes |
| `state` | Saved by state coverage from the capture; the time of a call is random | The capture, return values and callbacks | Yes |
| `full` | Saved by state coverage from the capture; calls placed by the key moments that the observer measured | The capture, return values and callbacks | Yes |

The firmware starts again before every round. In a comparison every method runs the same number of cases: `--hours 0 --rounds <cases>`.

Only one program can use the boards at a time.

### 4.1 One driver

```bash
python -m host.campaign hal-usart-tx-head --out runs/first    # flashes the image; five methods, up to one hour each
python -m host.report runs/first
```

### 4.2 Several builds and seeds

```bash
python -m host.campaign zephyr-uart-tx-head hal-uart-tx-head hal-usart-tx-head --seed 1 2 3 --rounds 3000 --hours 0 --out runs/comparison
python -m host.report runs/comparison
```

### 4.3 Options

| Option | Default | Meaning |
|---|---|---|
| `--method` | `random theoretical observation state full` | The methods to run |
| `--seed` | `1` | Selects the random cases. With the same seed all methods begin with the same 8 cases, and `random` and `observation` run the same cases throughout |
| `--rounds` | `20000` | A run of `state` or `full` ends when so many test cases in a row have shown nothing new: no new state combination and no new set of broken promises. The other methods count nothing as new and end after so many cases. The repeats of rounds with an alarm come on top |
| `--hours` | `1` | Longest time of a run, of every method. 0: no limit of time, and exactly `--rounds` cases |
| `--out` | `runs/campaign` | Folder for the logs |

Finished logs are kept, so the same command continues after a stop. If a campaign stops with `the serial bridge took no data`, unplug the Pandora, plug it in and start the same command again.

### 4.4 Parameters of the test cases

[configs/bench.json](configs/bench.json) has one entry for each driver: the parameters of its test cases ([docs/records.md](docs/records.md#test-case)), and how its output is read.

| Field | Meaning |
|---|---|
| `speeds` | Clock rates to test, in Hz |
| `most` | Largest request to test, in data units |
| `clocks` | Length of a request on the line in clocks: the clocks before its first data unit, and the clocks of each data unit. `why` says where it comes from |
| `signal` | How to read the output of the driver in the capture of the observer: `code` names the decoder, `lines` the observer channels of its lines (channel 1 if left out), the other values are options of the decoder ([docs/observer.md](docs/observer.md#from-the-capture-to-data-units)) |

## 5. Results and audit

### 5.1 Logs

Each build, method and seed gives one file, `<build>.<method>.<seed>.jsonl`, with one JSON object on each line. Beside it, `<build>.<method>.<seed>.alarms` lists the cases in which the method found a broken promise: the line of the round in the log, the case and the broken promises. The first line of the log names the campaign:

```json
{"build": "hal-usart-tx-head", "method": "full", "seed": 1, "rounds": 20000, "hours": 1, "image_sha256": "...", "evidence": "wire", "observer_hz": 16000000}
```

Every other line is one round:

```json
{"by": "time", "speed": 921600, "steps": [[0, 46, 0, 0], [1, 0, 38203, 1250], [0, 3, 12, -1], [0, 8, 82535, 0]], "reply": "R 39 4 ...", "wire": {"hz": 16000000, "channels": [[0, 1, 1, "..."], [0, 0, 0, "..."], null, null]}}
```

| Field | Meaning |
|---|---|
| `by` | How the case was made: `new` (random), `time` (time mutation), `change` (random mutation), `sequence` (sequence mutation), `retest` (one of the three repeats of the first round with each set of broken promises) |
| `speed` | Clock rate of the peripheral in Hz |
| `steps` | The calls: index in `calls` of the contract, size in data units, gap after the return of the call before in CPU cycles of 12.5 ns, and the cycles at the end of the gap with interrupts masked, 0 for none. -1 in their place: the call is made in the next callback, and the gap counts from there. The last call is one more request long after the others |
| `reply` | The raw `R` line of the target, from which the calls and the notifications of the record are read ([docs/protocol.md](docs/protocol.md#r-line)), `null` if the firmware no longer answers |
| `wire` | The capture of the observer, from which the data units of the record are read. `hz`: ticks of its timer in one second. `channels`: for the marker and for each channel that the signal uses, the flags, the level at the start, the level at the stop and the edges, as in the `D` line ([docs/protocol.md](docs/protocol.md#d-line)); `null` for a channel that was not captured. `null` in a round without a reply, and in the rounds of `random` and `theoretical`, which do not use the observer |

### 5.2 Report

`python -m host.report <folder>...` judges every round of the raw logs again by the evidence of its method: the reports, the computed timing or the capture. No method is counted against the evidence of another one. The first table has one line for each build and method:

```text
| Build | Method | Rounds | No evidence | Alarms | States | First | Retests |
```

| Column | Meaning |
|---|---|
| Rounds | All rounds of the build and method, over all seeds |
| No evidence | Rounds that the method cannot judge: no usable capture, or a record without all notifications. They are in Rounds and in no other column; the reasons follow the tables |
| Alarms | Rounds in which the method reports a broken promise, or the firmware no longer answers |
| States | State combinations that the method reached, each method counting by its own evidence. By the reports alone the data of a request moves until its end is told and has ended after it, so of the nine cells ([docs/method.md](docs/method.md#state-coverage)) only S4, S8 and S9 are reached |
| First | For each seed the number of the first round with an alarm, `-` without one |
| Retests | Repeats in which the method raised an alarm again, whichever, out of the repeats that it can judge |

The second table lists the broken promises behind the alarms, each with its number of rounds. They are explained in [docs/method.md](docs/method.md#oracle):

```text
| Build | Method | Broken promises, with their rounds |
```

The third table has one line for each broken promise of a build. For each method and seed it gives the number of the first round in which the method reported the promise, `-` without one:

```text
| Build | Broken promise, first round | random | theoretical | observation | state | full |
```

Whether an alarm is a problem of the driver is decided by the audit (Section 5.3), the same for every method. The methods are compared by the problems that it confirms: for each method the confirmed problems among its alarms, its alarms that are no problem, the confirmed problems that it did not report, and the first case with a confirmed problem.

The tables are computed from the raw logs alone, so anyone can compute them again from the folder of the logs.

### 5.3 Audit an alarm

1. Print one round of each kind of alarm, or the round of one line of the log:

```bash
python -m host.audit runs/first/hal-usart-tx-head.full.1.jsonl
python -m host.audit runs/first/hal-usart-tx-head.full.1.jsonl 40
```

The output is a timeline of the record in CPU cycles, then the verdicts, then the adapter and the contract with the place of each quotation:

| Line | From |
|---|---|
| `2  HAL_USART_Transmit_DMA, 46 units`, `2  returns 0`, `notification C` | Calls and notifications of the record |
| `line: data unit 1 of call 2 begins`, `line: data unit 46 of call 2 ends`, `line: data unit of no request begins` | Capture of the observer. Data units that follow each other in a request are one entry |
| `computed: data of call 2 complete at the earliest` | Clock rate and size |
| `-> by the reports: ...`, `-> by the model: ...`, `-> by the capture: ...` | The broken promises by each source of evidence |

2. Answer the questions in this order. A problem of the driver passes all of them:

| Question | How to check | If not |
|---|---|---|
| Does the documentation say what the contract says? | Read the quotation at its `file:line` | A false alarm of the contract: count it as such |
| Does the alarm come back at the same gaps? | `python -m host.sweep <log> <line>` repeats the round with the gap before the last call of its case moved cycle by cycle, starts the firmware again before each round, judges each round by the evidence of the method of the log, and lists the gaps with a problem. `--call <number>` moves another call | Do not count it |
| Does a change of the driver alone remove it? | Write the smallest patch, build it (Section 2.3), then `python -m host.sweep <log> <line> --build <patched build>` and a campaign on the patched build | Look for the cause elsewhere |

3. Count the causes. One problem is one patch: the smallest change of the driver that removes its alarms. With all patches of a driver no alarm is left. The precision is the number of problems divided by the number of causes of alarms.

### 5.4 Confirm a problem without this tool

A minimal program is an application of the framework of its driver and is built with that framework alone, from the sources of Section 2.1. It makes the calls of one problem at every delay of a range, and prints what the driver reported for each range of delays with the same outcome. It needs the target board with its console, and neither the bench firmware nor the observer.

| Program in `firmware/minimal` | Framework | The calls of a run |
|---|---|---|
| `hal-uart-tx`, `hal-usart-tx` | ST's HAL with ST's start-up code | Send three bytes by DMA, abort after the delay |
| `hal-spi-txrx` | The same | Transfer eight bytes by DMA in both directions, abort after the delay |
| `hal-can-tx` | The same | Send two frames; the callback of the first one aborts all mailboxes after the delay |
| `zephyr-uart-tx` | Zephyr | Send, abort, send again after the delay, then send two more buffers |
| `chibios-uart-tx` | ChibiOS | Send eight frames, stop after the delay |
| `mbed-spi` | Mbed OS | Transfer, abort after the delay, transfer again |
| `nuttx-oneshot` | NuttX | Start a oneshot timer, cancel it after the delay, start the next one |
| `riot-can-tx` | RIOT | Send a frame, abort it after the delay, send the next frame |
| `rtthread-timer` | RT-Thread | Start a oneshot timer, stop it after the delay, start the next one |

```bash
firmware/minimal/build.sh hal-uart-tx head                         # $OUT/minimal-hal-uart-tx-head/image.hex
firmware/minimal/build.sh hal-uart-tx head.p1 <patch>...           # the same program with a changed driver
python -m host.minimal hal-uart-tx-head hal-uart-tx-head.p1        # flashes each build and prints what it writes
```

```text
hal-uart-tx-head
  HAL_UART_Transmit_DMA(3 bytes), then HAL_UART_AbortTransmit_IT() after a delay in CPU cycles (80 MHz)
  0-1028: abort complete callback
  1032-1064: abort complete callback, Tx complete callback
  1068-2796: abort complete callback
  2800-3200: Tx complete callback, abort complete callback
```

Each line is a range of delays in CPU cycles and what the program noted in the runs of that range, in order. A line that the released driver prints and the changed one does not is the problem that the change removes. The version label and the patches are those of Section 2.3.

A program is its folder: `main.c` or `main.cpp` and the application files of its framework. All programs share `sweep.h`, which waits for the delay with the cycle counter, keeps the notes of a run and prints the lines. The programs of the HAL share `hal.h` for clock, console and pins. Every program writes to USART1 on PA9 at 115200 baud, the serial port of the ST-LINK.

### 5.5 Record a problem

| What | Place |
|---|---|
| The smallest change, with its cause in the first lines | `patches/<driver>-<number>.diff` |
| The images with and without it | `firmware/images`, with a line in its `build.sh` and in `configs/target.sha256` |

## 6. Add a driver

1. **Set-up.** Make the folder `firmware/target/adapters/<driver>` with its `setup.md`: the calls, the letter of each callback, the pins, the settings and the clock rate, in the form of the other drivers. A pin that the driver does not drive all the time gets a pull to the level at which its line rests ([docs/observer.md](docs/observer.md#resting-levels)).
   - A `hal-` adapter is one file and uses `adapters/hal.h`; a new HAL module needs its line in `adapters/hal.Kconfig`. A Zephyr adapter also has `prj.conf` and `app.overlay`.
   - An adapter of another framework is named `<framework>-<driver>`. The framework has a folder `firmware/target/stacks/<framework>` with its `build.sh`, which takes the arguments of `firmware/target/build.sh` and writes `$OUT/<driver>-<version>/image.hex`, with the settings of the framework for this board and with the code that starts the framework before the bench core. The bench core is compiled as it is. A header that the adapters of the framework share is named in `SHARED` of `host/contracts.py`.
   - Files beside the adapter: NuttX `board.c`, what the board code of NuttX does for the driver, and `defconfig`, the options of NuttX that the driver needs; RIOT `modules.mk`, the modules of RIOT that the driver needs; RT-Thread, if needed, `rtconfig.h` with more options. An adapter of Mbed OS is `adapter.cpp`. A new CMSIS-Driver needs its case in `stacks/cmsis/build.sh` and its settings in `stacks/cmsis/cfg/<driver>`.
2. **Sources.** A driver from another repository needs a line in `firmware/sources.sh`.
3. **Calls, documentation, parameters and signal.** Add the calls and the documentation files of the driver to `contracts/drivers.json` (Section 3.2) and the driver to `configs/bench.json` (Section 4.4). Its `signal` entry names the decoder of its output and the observer channels of its lines. An output that no decoder reads needs a new decoder in `host/wire.py` ([docs/observer.md](docs/observer.md#from-the-capture-to-data-units)). Put its lines on pins that a wire of Section 1.2 already reaches; a line that rests low cannot go to channel 3 or 4.
4. **Contract.** Generate and check it (Section 3.4).
5. **Adapter and build.** Generate the adapter (Section 3.5), then `firmware/target/build.sh <driver> <version>`.
6. **Comparison and audit.** Sections 4.1 and 5.
7. **Records.** Add the driver to Section 2.2, its images to `firmware/images` with a line in `build.sh` there and in `configs/target.sha256`. `python -m pytest -q tests` checks the adapter, the entry in `contracts/drivers.json`, the contract, the row in Section 2.2, the image and its checksum.
