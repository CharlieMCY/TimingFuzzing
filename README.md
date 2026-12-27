# STM32 Timing Fuzzing Bench

A bench for timing tests of asynchronous STM32 peripheral drivers on the real chip: a target board runs the driver, and an observer board captures what the driver puts on its pins. This document covers the hardware, the software environment, the drivers, the observer firmware, the check of the wiring and the contracts of the drivers.

## 1. Hardware

### 1.1 Boards

| Part | Used here |
|---|---|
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
| CAN1 transmit, or the output of TIM4 | J3-12, PB9 | PC9 |
| Ground | J3-10, GND | GND |

   - **Pandora J3** runs along the top edge and has two rows of ten pins. In its inner row, pin 1 is the square pad at the right end. Counting to the left: PC4, PB10, PB12, PB14, PC2, PD13, PD15, PC7, PB8, GND. The outer row faces it pin by pin: PA4, PB11, PB13, PB15, PD12, PD14, PC6, PA8, PB9, 3V3. PB15 is the outer pin opposite PB14, and PB9 the outer pin opposite PB8. Leave the 3V3 pin next to PB9 unconnected.
   - **Apollo** pins are labelled PC6 to PC9. On older F767 base boards use connector P7: `DCMI_D0` to `DCMI_D3` are PC6 to PC9. On the H743, find the pins in the base-board schematic. Remove any expansion module that uses these pins, and leave the SD card slot empty: it shares PC8 and PC9.
   - **Apollo serial jumpers** connect the USB-to-serial bridge to USART1: RXD to PA9, TXD to PA10. Keep BOOT0 at the normal-boot position.

4. Connect the `ST_LINK` USB connector of the Pandora, next to its ON/OFF switch, and the USB-to-serial connector of the Apollo to the host. Switch both boards on. If Ubuntu runs in a virtual machine, attach the USB devices `STM32 STLink` and `USB Serial` to it.

Leave all other pins and the `USB_OTG` connector unconnected.

## 2. Software environment

The host runs Ubuntu 22.04.5 LTS on ARM64 and needs 12 GB of free disk space. Python 3.12 and CMake come with Section 2.2.

### 2.1 Packages

```bash
sudo apt update
sudo apt install --yes git curl wget ca-certificates xz-utils file build-essential ninja-build \
  libusb-1.0-0 usbutils stm32flash
sudo usermod -aG dialout,plugdev "$USER"         # then log out and log in again
```

The build of NuttX also needs `kconfig-frontends`. Install the Ubuntu package of that name with the others, or run `firmware/target/stacks/nuttx/tools.sh` after Section 2.2: it downloads the package and unpacks it into `.work/tools/nuttx` without installing it.

### 2.2 Python environment and toolchain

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

The C library of this compiler is newlib. Zephyr builds its own C library, picolibc, from the source of Section 3.1.

### 2.3 Connect the target board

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

3. Keep a copy of the factory firmware: every program that is flashed later overwrites it. `tgt_ocd` runs OpenOCD on the probe. The second command writes the copy back:

```bash
mkdir -p runs/pandora
tgt_ocd -c init -c 'reset halt' -c "dump_image {$LAB/runs/pandora/factory-flash.bin} 0x08000000 0x80000" -c 'reset run' -c shutdown
tgt_ocd -c "program {$LAB/runs/pandora/factory-flash.bin} 0x08000000 verify reset exit"
```

4. Check the connection:

```bash
tgt_ocd -c init -c 'reset halt' -c 'flash probe 0' -c 'reset run' -c shutdown    # STM32L49/L4Axx, 512kbytes
```

### 2.4 Connect the observer board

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

For the H743 the second line is `export CHIP=h743 FAMILY=stm32h7xx PART=STM32H743xx DMA_RAM=0x30000000`, and the device ID is `0x0450`.

Flashing the observer overwrites the factory firmware of the board. To keep a copy first, 1 MB on the F767 and 2 MB (`2097152`) on the H743, and to write it back later; if the read stops with an error, run it again:

```bash
mkdir -p runs/apollo
obs_stm32flash -r runs/apollo/factory-flash.bin -S 0x08000000:1048576
obs_stm32flash -w runs/apollo/factory-flash.bin -v
```

### 2.5 Check the installation

```bash
python -m pytest -q tests                        # tests that need a board are skipped
```

## 3. Drivers

### 3.1 Sources

Every source is the head of its repository as it was read on 2026-12-24 at 05:14 UTC (the two CMSIS repositories at 05:30 UTC), or the commit that such a head names for one of its parts.

| Source | Branch | Commit |
|---|---|---|
| Zephyr 4.5.99 | main | [zephyrproject-rtos/zephyr at 5a8ad247](https://github.com/zephyrproject-rtos/zephyr/tree/5a8ad247450360f2059e88e2d2542eac74b53c87) |
| STM32Cube HAL as Zephyr ships it, which the drivers of Zephyr are built on | the commit that Zephyr names | [zephyrproject-rtos/hal_stm32 at 33c37c1c](https://github.com/zephyrproject-rtos/hal_stm32/tree/33c37c1c6e7c69ab953c1ad9de764b84c27846a2/stm32cube/stm32l4xx) |
| picolibc, the C library that Zephyr builds from source | the commit that Zephyr names | [zephyrproject-rtos/picolibc at 01254932](https://github.com/zephyrproject-rtos/picolibc/tree/01254932e8e81085817ed61fd858648584ffe37c) |
| CMSIS core headers, two modules of Zephyr | the commits that Zephyr names | [zephyrproject-rtos/cmsis at 512cc7e8](https://github.com/zephyrproject-rtos/cmsis/tree/512cc7e895e8491696b61f7ba8066b4a182569b8), [zephyrproject-rtos/CMSIS_6 at 1c1840af](https://github.com/zephyrproject-rtos/CMSIS_6/tree/1c1840af7a7e757d6e2fec3ddb0e5ce0dfcc93c8) |
| STM32Cube HAL for the STM32L4, ST's own repository: the `hal-` drivers, and what the CMSIS-Driver lies on | master | [STMicroelectronics/stm32l4xx-hal-driver at a369bff0](https://github.com/STMicroelectronics/stm32l4xx-hal-driver/tree/a369bff07f72ffa7cc06e7ae53f5a1c6519d11de) |
| CMSIS device files for the STM32L4, for the `hal-` drivers and the CMSIS-Driver | master | [STMicroelectronics/cmsis-device-l4 at ca0bfa2b](https://github.com/STMicroelectronics/cmsis-device-l4/tree/ca0bfa2b8b68dc2994b27fba0a10dfd28d086ee1) |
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

### 3.2 Drivers

A driver has the same name everywhere.

| Driver | Calls | Source file | Hardware |
| --- | --- | --- | --- |
| `zephyr-uart-tx` | `uart_tx`, `uart_tx_abort` | [uart_stm32.c](https://github.com/zephyrproject-rtos/zephyr/blob/5a8ad247450360f2059e88e2d2542eac74b53c87/drivers/serial/uart_stm32.c) | USART3 TX on PB10 |
| `zephyr-spi` | `spi_transceive_cb` | [spi_stm32.c](https://github.com/zephyrproject-rtos/zephyr/blob/5a8ad247450360f2059e88e2d2542eac74b53c87/drivers/spi/spi_stm32.c) | SPI2 on PB10, PB15 |
| `zephyr-can-tx` | `can_send`, `can_stop` with `can_start` | [can_stm32_bxcan.c](https://github.com/zephyrproject-rtos/zephyr/blob/5a8ad247450360f2059e88e2d2542eac74b53c87/drivers/can/can_stm32_bxcan.c) | CAN1 in loopback, TX on PB9 |
| `zephyr-counter` | `counter_set_channel_alarm`, `counter_cancel_channel_alarm` | [counter_stm32_timer.c](https://github.com/zephyrproject-rtos/zephyr/blob/5a8ad247450360f2059e88e2d2542eac74b53c87/drivers/counter/counter_stm32_timer.c) | TIM2, output on PB10 |
| `zephyr-dma` | `dma_config` with `dma_start`, `dma_stop`, `dma_get_status` | [dma_stm32.c](https://github.com/zephyrproject-rtos/zephyr/blob/5a8ad247450360f2059e88e2d2542eac74b53c87/drivers/dma/dma_stm32.c) | DMA1, memory to the pin PB10 |
| `hal-uart-tx` | `HAL_UART_Transmit_DMA`, `HAL_UART_AbortTransmit_IT`, `HAL_UART_GetState` | [stm32l4xx_hal_uart.c](https://github.com/STMicroelectronics/stm32l4xx-hal-driver/blob/a369bff07f72ffa7cc06e7ae53f5a1c6519d11de/Src/stm32l4xx_hal_uart.c) | USART3 TX on PB10 |
| `hal-usart-tx` | `HAL_USART_Transmit_DMA`, `HAL_USART_Abort_IT`, `HAL_USART_GetState` | [stm32l4xx_hal_usart.c](https://github.com/STMicroelectronics/stm32l4xx-hal-driver/blob/a369bff07f72ffa7cc06e7ae53f5a1c6519d11de/Src/stm32l4xx_hal_usart.c) | USART3 TX on PB10 |
| `hal-irda-tx` | `HAL_IRDA_Transmit_DMA`, `HAL_IRDA_AbortTransmit_IT`, `HAL_IRDA_GetState` | [stm32l4xx_hal_irda.c](https://github.com/STMicroelectronics/stm32l4xx-hal-driver/blob/a369bff07f72ffa7cc06e7ae53f5a1c6519d11de/Src/stm32l4xx_hal_irda.c) | USART3 TX on PB10 |
| `hal-smartcard-tx` | `HAL_SMARTCARD_Transmit_DMA`, `HAL_SMARTCARD_AbortTransmit_IT`, `HAL_SMARTCARD_GetState` | [stm32l4xx_hal_smartcard.c](https://github.com/STMicroelectronics/stm32l4xx-hal-driver/blob/a369bff07f72ffa7cc06e7ae53f5a1c6519d11de/Src/stm32l4xx_hal_smartcard.c) | USART3 TX on PB10 |
| `hal-spi-tx` | `HAL_SPI_Transmit_DMA`, `HAL_SPI_Abort_IT`, `HAL_SPI_GetState` | [stm32l4xx_hal_spi.c](https://github.com/STMicroelectronics/stm32l4xx-hal-driver/blob/a369bff07f72ffa7cc06e7ae53f5a1c6519d11de/Src/stm32l4xx_hal_spi.c) | SPI2 on PB10, PB15 |
| `hal-spi-txrx` | `HAL_SPI_TransmitReceive_DMA`, `HAL_SPI_Abort_IT`, `HAL_SPI_GetState` | [stm32l4xx_hal_spi.c](https://github.com/STMicroelectronics/stm32l4xx-hal-driver/blob/a369bff07f72ffa7cc06e7ae53f5a1c6519d11de/Src/stm32l4xx_hal_spi.c) | SPI2 on PB10, PB15 |
| `hal-can-tx` | `HAL_CAN_AddTxMessage`, `HAL_CAN_AbortTxRequest`, `HAL_CAN_IsTxMessagePending` | [stm32l4xx_hal_can.c](https://github.com/STMicroelectronics/stm32l4xx-hal-driver/blob/a369bff07f72ffa7cc06e7ae53f5a1c6519d11de/Src/stm32l4xx_hal_can.c) | CAN1 in loopback, TX on PB9 |
| `hal-dma` | `HAL_DMA_Start_IT`, `HAL_DMA_Abort_IT`, `HAL_DMA_GetState` | [stm32l4xx_hal_dma.c](https://github.com/STMicroelectronics/stm32l4xx-hal-driver/blob/a369bff07f72ffa7cc06e7ae53f5a1c6519d11de/Src/stm32l4xx_hal_dma.c) | DMA1, memory to the pin PB10 |
| `chibios-spi` | `spiStartSend`, `spiStopTransfer`; in a callback and with interrupts masked `spiStartSendI`, `spiStopTransferI` | [hal_spi_v2.inc](https://github.com/ChibiOS/ChibiOS/blob/fd2e59c34878b1ef93ef5358f11fb5cc830027ff/os/hal/src/hal_spi_v2.inc), [hal_spi_v2_lld.c](https://github.com/ChibiOS/ChibiOS/blob/fd2e59c34878b1ef93ef5358f11fb5cc830027ff/os/hal/ports/STM32/LLD/SPIv2/hal_spi_v2_lld.c) | SPI2 on PB10, PB15 |
| `chibios-uart-tx` | `uartStartSend`, `uartStopSend`; in a callback and with interrupts masked `uartStartSendI`, `uartStopSendI` | [hal_uart.c](https://github.com/ChibiOS/ChibiOS/blob/fd2e59c34878b1ef93ef5358f11fb5cc830027ff/os/hal/src/hal_uart.c), [hal_uart_lld.c](https://github.com/ChibiOS/ChibiOS/blob/fd2e59c34878b1ef93ef5358f11fb5cc830027ff/os/hal/ports/STM32/LLD/USARTv2/hal_uart_lld.c) | USART3 TX on PB10 |
| `chibios-can-tx` | `canTransmitTimeout`, `canTryAbortX`; in a callback and with interrupts masked `canTryTransmitI` | [hal_can.c](https://github.com/ChibiOS/ChibiOS/blob/fd2e59c34878b1ef93ef5358f11fb5cc830027ff/os/hal/src/hal_can.c), [hal_can_lld.c](https://github.com/ChibiOS/ChibiOS/blob/fd2e59c34878b1ef93ef5358f11fb5cc830027ff/os/hal/ports/STM32/LLD/CANv1/hal_can_lld.c) | CAN1 in loopback, TX on PB9 |
| `cmsis-spi` | `ARM_SPI_Send`, `ARM_SPI_Control` with `ARM_SPI_ABORT_TRANSFER`, `ARM_SPI_GetStatus` | [SPI_STM32.c](https://github.com/Open-CMSIS-Pack/CMSIS-Driver_STM32/blob/bf8563054bb169d9c028ad5d8b9259c0056003d4/Drivers/SPI_STM32.c) | SPI2 on PB10, PB15 |
| `cmsis-usart-tx` | `ARM_USART_Send`, `ARM_USART_Control` with `ARM_USART_ABORT_SEND`, `ARM_USART_GetStatus` | [USART_STM32.c](https://github.com/Open-CMSIS-Pack/CMSIS-Driver_STM32/blob/bf8563054bb169d9c028ad5d8b9259c0056003d4/Drivers/USART_STM32.c) | USART3 TX on PB10 |
| `rtthread-uart-tx` | `rt_device_write` on a serial device opened for DMA transmission | [dev_serial.c](https://github.com/RT-Thread/rt-thread/blob/2b9d73da3cd85b2ba1cd50e116bfd4a8c5542595/components/drivers/serial/dev_serial.c), [drv_usart.c](https://github.com/RT-Thread/rt-thread/blob/2b9d73da3cd85b2ba1cd50e116bfd4a8c5542595/bsp/stm32/libraries/HAL_Drivers/drivers/drv_usart.c) | USART3 TX on PB10 |
| `rtthread-timer` | `rt_device_write`, `rt_device_control` with `CLOCK_TIMER_CTRL_STOP` on a timer device | [clock_timer.c](https://github.com/RT-Thread/rt-thread/blob/2b9d73da3cd85b2ba1cd50e116bfd4a8c5542595/components/drivers/clock_time/clock_timer.c), [drv_tim.c](https://github.com/RT-Thread/rt-thread/blob/2b9d73da3cd85b2ba1cd50e116bfd4a8c5542595/bsp/stm32/libraries/HAL_Drivers/drivers/drv_tim.c) | TIM2, shown by TIM4 on PB9 |
| `nuttx-timer` | `ioctl` with `TCIOC_SETTIMEOUT` and `TCIOC_START`, `TCIOC_STOP`, `TCIOC_GETSTATUS` on `/dev/timer0` | [timer.c](https://github.com/apache/nuttx/blob/cd551311738d66e12082efa8053dac5788c3d63e/drivers/timers/timer.c), [stm32_tim_lowerhalf.c](https://github.com/apache/nuttx/blob/cd551311738d66e12082efa8053dac5788c3d63e/arch/arm/src/common/stm32/stm32_tim_lowerhalf.c) | TIM2, shown by TIM4 on PB9 |
| `nuttx-oneshot` | `ioctl` with `OSIOC_START`, `OSIOC_CANCEL` on `/dev/oneshot0` | [oneshot.c](https://github.com/apache/nuttx/blob/cd551311738d66e12082efa8053dac5788c3d63e/drivers/timers/oneshot.c), [stm32_oneshot.c](https://github.com/apache/nuttx/blob/cd551311738d66e12082efa8053dac5788c3d63e/arch/arm/src/common/stm32/stm32_oneshot.c) | TIM2, output on PB10 |
| `riot-can-tx` | `send`, `abort` of a CAN device | [classiccan.c](https://github.com/RIOT-OS/RIOT/blob/f295aa797db6c3155b0b90da12eeeb8dcfb1dc4b/cpu/stm32/periph/classiccan.c) | CAN1 in loopback, TX on PB9 |
| `riot-timer` | `timer_set`, `timer_clear` | [timer.c](https://github.com/RIOT-OS/RIOT/blob/f295aa797db6c3155b0b90da12eeeb8dcfb1dc4b/cpu/stm32/periph/timer.c) | TIM2, output on PB10 |
| `mbed-uart-tx` | `SerialBase::write`, `SerialBase::abort_write` | [SerialBase.cpp](https://github.com/mbed-ce/mbed-os/blob/c0a189871ca60d257c8a5c5c1ecbfd519df0fd3b/drivers/source/SerialBase.cpp), [serial_device.c](https://github.com/mbed-ce/mbed-os/blob/c0a189871ca60d257c8a5c5c1ecbfd519df0fd3b/targets/TARGET_STM/TARGET_STM32L4/serial_device.c) | USART3 TX on PB10 |
| `mbed-spi` | `SPI::transfer`, `SPI::abort_all_transfers` | [SPI.cpp](https://github.com/mbed-ce/mbed-os/blob/c0a189871ca60d257c8a5c5c1ecbfd519df0fd3b/drivers/source/SPI.cpp), [stm_spi_api.c](https://github.com/mbed-ce/mbed-os/blob/c0a189871ca60d257c8a5c5c1ecbfd519df0fd3b/targets/TARGET_STM/stm_spi_api.c) | SPI2 on PB10, PB15 |
| `mbed-can-tx` | `RawCAN::write` | [CAN.cpp](https://github.com/mbed-ce/mbed-os/blob/c0a189871ca60d257c8a5c5c1ecbfd519df0fd3b/drivers/source/CAN.cpp), [can_api.c](https://github.com/mbed-ce/mbed-os/blob/c0a189871ca60d257c8a5c5c1ecbfd519df0fd3b/targets/TARGET_STM/can_api.c) | CAN1 in loopback, TX on PB9 |

## 4. Observer firmware

```bash
firmware/observer/build.sh
sha256sum -c configs/observer.sha256             # build/f767/observer.bin: OK
obs_stm32flash -w "$OUT/$CHIP/observer.bin" -v   # ... (100.00%) Done.
```

If flashing stops with an error, run it again.

## 5. Check of the wiring

The check drives the four wired pins of the target low, then each of them high alone, then all high, and reads the levels on the observer. The observer runs its firmware (Section 4), and the target runs the GPIO shell of Zephyr:

```bash
cmake -G Ninja -S "$WS/zephyr/samples/subsys/shell/shell_module" -B "$OUT/shell" -DBOARD=pandora_stm32l496 \
  -DBOARD_ROOT="$BOARD_ROOT" -DZephyr_DIR="$WS/zephyr/share/zephyr-package/cmake" \
  -DZEPHYR_MODULES="$WS/modules/hal/cmsis;$WS/modules/hal/cmsis_6;$WS/modules/hal/stm32;$WS/modules/lib/picolibc" \
  -DCONFIG_GPIO_SHELL=y
cmake --build "$OUT/shell" -j 4
sha256sum -c configs/firmware.sha256             # build/shell/zephyr/zephyr.bin: OK
tgt_ocd -c "program {$OUT/shell/zephyr/zephyr.elf} verify reset exit"
python -m host.wirecheck
```

```text
observer: O 2 f767 16000000 4
step  target           target 10 12 15 9    observer PINS   expected     result
1     all output low   0 0 0 0              P 0 0 0 0       0 0 0 0      OK
2     10 high          1 0 0 0              P 1 0 0 0       1 0 0 0      OK
3     12 high          0 1 0 0              P 0 1 0 0       0 1 0 0      OK
4     15 high          0 0 1 0              P 0 0 1 0       0 0 1 0      OK
5     9 high           0 0 0 1              P 0 0 0 1       0 0 0 1      OK
6     all output high  1 1 1 1              P 1 1 1 1       1 1 1 1      OK
wiring OK
```

A failed check prints a hint: a wire in another hole, wires that touch, or a channel that never changes.

## 6. Contracts

The contract of a driver is `contracts/<driver>.json` ([docs/contract.md](docs/contract.md)). A language model writes it from the prompt [contracts/prompt.md](contracts/prompt.md), the calls of the driver and its documentation, both named in [contracts/drivers.json](contracts/drivers.json).

The contracts and the adapters (Section 7) of this repository were written by Claude Opus 5.5 (`claude-opus-5-5`) with the reasoning effort `max`.

```bash
CLAUDE=<the program of Claude Code> contracts/generate.sh [<driver>...]    # all drivers, if none is named
python -m host.contracts check [<driver>...]                               # <driver>: ok
```

[contracts/generate.sh](contracts/generate.sh) makes one call of Claude Code for each driver, from an empty folder:

```bash
python -m host.contracts prompt <driver> > input.txt
claude -p --model claude-opus-5-5 --effort max --tools "" --system-prompt "" --setting-sources "" \
    --strict-mcp-config --disable-slash-commands --no-session-persistence --output-format json < input.txt
```

The input and the whole reply of each call are kept in `runs/contracts/`.

## 7. Adapters

The adapter of a driver is the folder `firmware/target/adapters/<driver>`: the files through which the bench calls the driver. A language model writes it from the prompt [firmware/target/adapters/prompt.md](firmware/target/adapters/prompt.md) and what the prompt names:

| Part of the input | From |
|---|---|
| Contract of the driver | `contracts/<driver>.json` |
| Hardware that the driver uses on the board | `hardware` of the driver's form in [configs/bench.json](configs/bench.json) |
| Files with which the bench builds the adapters of the driver's framework | `firmware/target/stacks/<framework>/`, for Zephyr also `boards/alientek/pandora_stm32l496/` |
| Interface of the bench | [firmware/target/core/adapter.h](firmware/target/core/adapter.h) |
| Documentation of the driver | The files named in [contracts/drivers.json](contracts/drivers.json), as for the contract |
| Command that builds the adapter | [firmware/target/adapters/build.sh](firmware/target/adapters/build.sh) |

```bash
CLAUDE=<the program of Claude Code> firmware/target/adapters/generate.sh <driver>...
```

[firmware/target/adapters/generate.sh](firmware/target/adapters/generate.sh) makes one call of Claude Code for each driver, in the folder of the adapter, which is empty at first. The model writes the files, builds the adapter and corrects the files until the build has no errors and no warnings. It can read and write the files of this folder and run the one command that builds the adapter, and nothing else:

```bash
python -m host.adapters prompt <driver> > input.txt
cd firmware/target/adapters/<driver>
claude -p --model claude-opus-5-5 --effort max --system-prompt "" --setting-sources "" \
    --strict-mcp-config --disable-slash-commands --no-session-persistence \
    --tools "Bash,Read,Edit,Write" --permission-mode dontAsk \
    --allowedTools "Read(./**)" "Edit(./**)" "Bash(<repository>/firmware/target/adapters/build.sh <driver>)" \
    --output-format stream-json --verbose < input.txt
```

The input and everything that the program reports of each conversation are kept in `runs/adapters/`.

`firmware/images/<driver>.hex` is the image of an adapter that has made a request on the board, as `firmware/target/build.sh <driver> head` builds it:

```bash
sha256sum -c configs/target.sha256               # firmware/images/<driver>.hex: OK
```

## 8. Comparison of the methods

The five methods of [docs/method.md](docs/method.md) run on the two boards, on every driver that has an image in `firmware/images`, or on the drivers that are named:

```bash
python -m host.campaign [<driver>...] [--method random theoretical observation state full] \
    [--seed 1] [--cases 600] [--out runs/campaign]
```

Each driver, method and seed gives one log, `<out>/<driver>.<method>.<seed>.jsonl`: a head, then one line for each round with the test case, the record ([docs/record.md](docs/record.md)) and the broken promises that the method found. Finished logs are kept, so the same command goes on after a stop.
