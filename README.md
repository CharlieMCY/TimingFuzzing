# STM32 Timing Fuzzing Bench

This tool finds timing problems in STM32 peripheral drivers that work in the background: a call starts a transfer and returns, and an interrupt reports the end later. It makes the calls of a driver at chosen moments on the real chip, and compares every return value and every callback with what the documentation of the driver promises.

| Part | Place |
|---|---|
| Method: test cases, search and oracle. The same for every driver | [host/method.py](host/method.py), described in [docs/method.md](docs/method.md) |
| Firmware core. The same for every driver | [firmware/target/core](firmware/target/core) |
| Adapter: the calls and callbacks of one driver, in C | [firmware/target/adapters](firmware/target/adapters) |
| Contract: what the documentation of one driver promises, written by a language model | [contracts](contracts) |

The results are in [docs/findings.md](docs/findings.md), the state of the reference bench in [docs/bench.md](docs/bench.md).

## 1. Platform, installation and wiring

### 1.1 Platform

| Part | Used here |
|---|---|
| Host | Ubuntu 22.04.5 LTS, ARM64, Python 3.10, 8 GB of free disk space |
| Board | Alientek Pandora with STM32L496VET6 and on-board ST-LINK ([documentation](https://www.openedv.com/docs/boards/iot/zdyz_panduola.html)) |
| Cable | One USB data cable |

### 1.2 Wiring

1. Power off the board and turn it with the two USB connectors pointing right.
2. Find the 2×2 header labelled TXD and RXD. Pin 1 is the square pad at the bottom right. Fit the two jumpers horizontally:

| Jumper | Connects |
|---|---|
| Top row, pin 3 to pin 2 | `UART1_RX` (PA10) to `STLINK_TX` |
| Bottom row, pin 4 to pin 1 | `UART1_TX` (PA9) to `STLINK_RX` |

3. Connect the `ST_LINK` USB connector, next to the ON/OFF switch, to the host, and switch the board on. If Ubuntu runs in a virtual machine, attach the whole `STM32 STLink` USB device to it.

Leave all other pins and the `USB_OTG` connector unconnected. A second board can watch the signals of this one; no result needs it ([docs/observer.md](docs/observer.md)).

### 1.3 Packages

```bash
sudo apt update
sudo apt install --yes git curl wget ca-certificates xz-utils file build-essential cmake ninja-build \
  python3-dev python3-venv libusb-1.0-0 usbutils
sudo usermod -aG dialout,plugdev "$USER"         # then log out and log in again
```

### 1.4 Python environment and toolchain

1. Create the environment. Open every terminal in the repository root and start it with `source ./env.sh`:

```bash
mkdir -p .work/downloads .work/z1 build runs
python3 -m venv .venv
source ./env.sh
python -m pip install -r configs/python-versions.txt
```

2. Install the Zephyr SDK 0.17.0 with compiler and OpenOCD:

```bash
cd .work/downloads
for file in sha256.sum "zephyr-sdk-0.17.0_linux-$(uname -m)_minimal.tar.xz" "toolchain_linux-$(uname -m)_arm-zephyr-eabi.tar.xz"; do
  curl -fLO --retry 3 "https://github.com/zephyrproject-rtos/sdk-ng/releases/download/v0.17.0/$file"
done
sha256sum -c --ignore-missing sha256.sum         # two files OK
tar -xJf zephyr-sdk-*.tar.xz -C "$LAB/.work"
tar -xJf toolchain_*.tar.xz -C "$ZEPHYR_SDK_INSTALL_DIR"
"$ZEPHYR_SDK_INSTALL_DIR/setup.sh" -h            # All done.
cd "$LAB"
arm-zephyr-eabi-gcc --version | head -n 1        # arm-zephyr-eabi-gcc (Zephyr SDK 0.17.0) 12.2.0
"$OCD" --version                                 # Open On-Chip Debugger 0.11.0+dev-00728-gb6f95a16c
```

### 1.5 Connect the board

1. Allow access to the probe and the serial port, then unplug the board and plug it in again:

```bash
sudo install -m 0644 configs/90-bench-serial.rules "$SDKHOST/share/openocd/contrib/60-openocd.rules" /etc/udev/rules.d/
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

### 1.6 Check the installation

```bash
python -m pytest -q tests                        # no failures; tests that need a board are skipped
BENCH_HW=1 python -m pytest -q tests/test_hw_target_firmware.py tests/test_hw_lines.py -k target    # with the board, no failures
```

## 2. Drivers under test

### 2.1 Sources

| Source | Version | Download |
|---|---|---|
| Zephyr, build label `fixed` | 4.1.99 | [zephyrproject-rtos/zephyr at ccf07d45](https://github.com/zephyrproject-rtos/zephyr/tree/ccf07d45b531ec54cd2fb1eead901c480eecf062) |
| Zephyr, one commit earlier, build label `before` | 4.1.99 | [zephyrproject-rtos/zephyr at 56446ffb](https://github.com/zephyrproject-rtos/zephyr/tree/56446ffbe80d449628219d3ebe1b4f213ab100f4) |
| STM32Cube HAL for the STM32L4 as Zephyr ships it, build label `1.13.5` | 1.13.5 | [zephyrproject-rtos/hal_stm32 at 6e4716f8](https://github.com/zephyrproject-rtos/hal_stm32/tree/6e4716f8ac2c6e6159a958a836e1dcca06804456/stm32cube/stm32l4xx) |
| CMSIS core headers | 5.9.0 | [zephyrproject-rtos/cmsis at d1b8b20b](https://github.com/zephyrproject-rtos/cmsis/tree/d1b8b20b6278615b00e136374540eb1c00dcabe7) |
| STM32Cube HAL for the STM32L4, newest release on 2026-12-17, for Section 5.4 | 1.13.6 | [STMicroelectronics/stm32l4xx-hal-driver at 047a8610](https://github.com/STMicroelectronics/stm32l4xx-hal-driver/tree/047a8610c7dc0dcfdb4cd63b86cd3a2cbd3e5899) |
| CMSIS device files for the STM32L4, for Section 5.4 | 1.7.5 | [STMicroelectronics/cmsis-device-l4 at dc04e41a](https://github.com/STMicroelectronics/cmsis-device-l4/tree/dc04e41afbd7c204cd09f2fa5dd29658efbaff6c) |

Download all of them into `$WS` (`.work/z1`), 1.7 GB on disk. The script also checks that no file differs from its commit:

```bash
firmware/sources.sh                              # six lines that end in "unmodified"
```

The sources stay unmodified. A corrected driver is built from a copy.

### 2.2 Drivers

A driver has the same name everywhere: adapter, contract, builds and logs.

| Driver | Calls | Source file | Hardware |
|---|---|---|---|
| `zephyr-uart-tx` | `uart_tx`, `uart_tx_abort` | [uart_stm32.c](https://github.com/zephyrproject-rtos/zephyr/blob/ccf07d45b531ec54cd2fb1eead901c480eecf062/drivers/serial/uart_stm32.c) | USART3 TX on PB10 |
| `zephyr-spi` | `spi_transceive_cb` | [spi_ll_stm32.c](https://github.com/zephyrproject-rtos/zephyr/blob/ccf07d45b531ec54cd2fb1eead901c480eecf062/drivers/spi/spi_ll_stm32.c) | SPI2 on PB13, PB15 |
| `zephyr-can-tx` | `can_send`, `can_stop` with `can_start` | [can_stm32_bxcan.c](https://github.com/zephyrproject-rtos/zephyr/blob/ccf07d45b531ec54cd2fb1eead901c480eecf062/drivers/can/can_stm32_bxcan.c) | CAN1, internal loopback |
| `zephyr-counter` | `counter_set_channel_alarm`, `counter_cancel_channel_alarm` | [counter_ll_stm32_timer.c](https://github.com/zephyrproject-rtos/zephyr/blob/ccf07d45b531ec54cd2fb1eead901c480eecf062/drivers/counter/counter_ll_stm32_timer.c) | TIM2 |
| `zephyr-dma` | `dma_config` with `dma_start`, `dma_stop` | [dma_stm32.c](https://github.com/zephyrproject-rtos/zephyr/blob/ccf07d45b531ec54cd2fb1eead901c480eecf062/drivers/dma/dma_stm32.c) | DMA1, memory to memory |
| `hal-uart-tx` | `HAL_UART_Transmit_DMA`, `HAL_UART_AbortTransmit_IT` | [stm32l4xx_hal_uart.c](https://github.com/zephyrproject-rtos/hal_stm32/blob/6e4716f8ac2c6e6159a958a836e1dcca06804456/stm32cube/stm32l4xx/drivers/src/stm32l4xx_hal_uart.c) | USART3 TX on PB10 |
| `hal-usart-tx` | `HAL_USART_Transmit_DMA`, `HAL_USART_Abort_IT` | [stm32l4xx_hal_usart.c](https://github.com/zephyrproject-rtos/hal_stm32/blob/6e4716f8ac2c6e6159a958a836e1dcca06804456/stm32cube/stm32l4xx/drivers/src/stm32l4xx_hal_usart.c) | USART3 TX on PB10 |
| `hal-irda-tx` | `HAL_IRDA_Transmit_DMA`, `HAL_IRDA_AbortTransmit_IT` | [stm32l4xx_hal_irda.c](https://github.com/zephyrproject-rtos/hal_stm32/blob/6e4716f8ac2c6e6159a958a836e1dcca06804456/stm32cube/stm32l4xx/drivers/src/stm32l4xx_hal_irda.c) | USART3 TX on PB10 |
| `hal-smartcard-tx` | `HAL_SMARTCARD_Transmit_DMA`, `HAL_SMARTCARD_AbortTransmit_IT` | [stm32l4xx_hal_smartcard.c](https://github.com/zephyrproject-rtos/hal_stm32/blob/6e4716f8ac2c6e6159a958a836e1dcca06804456/stm32cube/stm32l4xx/drivers/src/stm32l4xx_hal_smartcard.c) | USART3 TX on PB10 |
| `hal-spi-tx` | `HAL_SPI_Transmit_DMA`, `HAL_SPI_Abort_IT` | [stm32l4xx_hal_spi.c](https://github.com/zephyrproject-rtos/hal_stm32/blob/6e4716f8ac2c6e6159a958a836e1dcca06804456/stm32cube/stm32l4xx/drivers/src/stm32l4xx_hal_spi.c) | SPI2 on PB13, PB15 |
| `hal-spi-txrx` | `HAL_SPI_TransmitReceive_DMA`, `HAL_SPI_Abort_IT` | [stm32l4xx_hal_spi.c](https://github.com/zephyrproject-rtos/hal_stm32/blob/6e4716f8ac2c6e6159a958a836e1dcca06804456/stm32cube/stm32l4xx/drivers/src/stm32l4xx_hal_spi.c) | SPI2 on PB13, PB15 |
| `hal-i2c-rx` | `HAL_I2C_Master_Receive_DMA`, `HAL_I2C_Master_Abort_IT` | [stm32l4xx_hal_i2c.c](https://github.com/zephyrproject-rtos/hal_stm32/blob/6e4716f8ac2c6e6159a958a836e1dcca06804456/stm32cube/stm32l4xx/drivers/src/stm32l4xx_hal_i2c.c) | I2C3 on PC0, PC1, on-board sensor |
| `hal-qspi-rx` | `HAL_QSPI_Command` with `HAL_QSPI_Receive_DMA`, `HAL_QSPI_Abort_IT` | [stm32l4xx_hal_qspi.c](https://github.com/zephyrproject-rtos/hal_stm32/blob/6e4716f8ac2c6e6159a958a836e1dcca06804456/stm32cube/stm32l4xx/drivers/src/stm32l4xx_hal_qspi.c) | On-board flash on PE10 to PE15 |
| `hal-can-tx` | `HAL_CAN_AddTxMessage`, `HAL_CAN_AbortTxRequest` | [stm32l4xx_hal_can.c](https://github.com/zephyrproject-rtos/hal_stm32/blob/6e4716f8ac2c6e6159a958a836e1dcca06804456/stm32cube/stm32l4xx/drivers/src/stm32l4xx_hal_can.c) | CAN1, internal loopback |
| `hal-adc` | `HAL_ADC_Start_DMA`, `HAL_ADC_Stop_DMA` | [stm32l4xx_hal_adc.c](https://github.com/zephyrproject-rtos/hal_stm32/blob/6e4716f8ac2c6e6159a958a836e1dcca06804456/stm32cube/stm32l4xx/drivers/src/stm32l4xx_hal_adc.c) | ADC1, internal reference |
| `hal-dma` | `HAL_DMA_Start_IT`, `HAL_DMA_Abort_IT` | [stm32l4xx_hal_dma.c](https://github.com/zephyrproject-rtos/hal_stm32/blob/6e4716f8ac2c6e6159a958a836e1dcca06804456/stm32cube/stm32l4xx/drivers/src/stm32l4xx_hal_dma.c) | DMA1, memory to memory |
| `hal-dma2d` | `HAL_DMA2D_Start_IT`, `HAL_DMA2D_Abort` | [stm32l4xx_hal_dma2d.c](https://github.com/zephyrproject-rtos/hal_stm32/blob/6e4716f8ac2c6e6159a958a836e1dcca06804456/stm32cube/stm32l4xx/drivers/src/stm32l4xx_hal_dma2d.c) | DMA2D, memory to memory |

### 2.3 Firmware images

The 33 images used for the results are in [firmware/images](firmware/images). `<driver>-<version>.hex` holds the released driver, and `.p1`, `.p12` and `.p123` after the version the driver with its patches 1, 1 and 2, and 1 to 3 from [patches](patches).

```bash
sha256sum -c --quiet configs/target.sha256       # no output
firmware/images/build.sh hal-spi-tx-1.13.5.p12   # builds it again: hal-spi-tx-1.13.5.p12: same
firmware/images/build.sh                         # all 33, about 20 minutes
```

To build one driver with a version label of your choice, for another Zephyr tree, or with patches:

```bash
firmware/target/build.sh hal-spi-tx 1.13.5
ZEPHYR_BASE="$WS/zephyr-before" firmware/target/build.sh zephyr-uart-tx before
firmware/target/build.sh hal-spi-tx 1.13.5.p12 patches/hal-spi-tx-1.diff patches/hal-spi-tx-2.diff
```

The image is `$OUT/<driver>-<version>/zephyr/zephyr.hex`. The commands of Section 4 take it from there, or from `firmware/images` if there is no such build.

## 3. Contracts

### 3.1 Structure

The contract of a driver is the file `contracts/<driver>.json`. It holds what the method needs to know about the driver, and nothing about the inside of the driver or about known problems. This is `contracts/zephyr-uart-tx.json`:

```json
{
  "calls": [
    {"name": "uart_tx", "type": "start", "ok": 0, "full": -16,
     "quotes": {"ok": "@retval 0 If successful.", "full": "@retval -EBUSY If There is already an ongoing transfer."}},
    {"name": "uart_tx_abort", "type": "stop", "ok": 0, "idle": -14, "reports": "request",
     "quotes": {"ok": "@retval 0 If successful.", "idle": "@retval -EFAULT There is no active transmission.", "reports": "Transmitting can be aborted using @ref uart_tx_abort ... #UART_TX_ABORTED event will be generated."}}
  ],
  "whole": "D", "cut": "X", "capacity": 1,
  "quotes": {"whole": "If whole buffer was transmitted #UART_TX_DONE is generated.", "cut": "Transmitting aborted due to timeout or uart_tx_abort call ... UART_TX_ABORTED", "capacity": "@retval -EBUSY If There is already an ongoing transfer."}
}
```

The oracle has two rules: every answer is right for at least one state the device can be in (rule 1); every accepted request ends exactly once, and what is reported is true (rule 2).

| Field | Meaning | Needed for |
|---|---|---|
| `calls` | The calls of the adapter, in its order | Test cases |
| `type` | `start`: the call opens a request, for example a transfer. `stop`: it ends the open requests early | Test cases, both rules |
| `ok` | Return value that accepts the call | Both rules |
| `full` | Start: return value when no more request fits | Rule 1 |
| `idle` | Stop: return value when no request is open | Rule 1 |
| `capacity` | Number of requests that can be open at the same time | Rule 1 |
| `reports` | Stop: what tells the caller that the requests have ended. `request`: one callback for each open request. `stop`: one callback for each stop. `return`: the return of the call | Rule 2 |
| `whole`, `cut` | Callbacks that mean "all data was transferred" and "ended early", as letters of the adapter | Rule 2 |
| `quotes` | The text of the documentation that states each value | Audit (Section 5.3) |

`null` means that the documentation leaves the value open. The oracle then does not judge it.

[contracts/drivers.json](contracts/drivers.json) has one entry for each driver. It is written by hand and promises nothing about the driver:

| Field | Meaning |
|---|---|
| `documentation` | Files that the language model reads, below `$WS` |
| `speeds` | Clock rates to test, in Hz |
| `most` | Largest request to test, in data units |
| `clocks` | Shortest duration of a request in clocks: fixed part, part for each data unit. `why` says where it comes from |

### 3.2 Files for the language model

| File | Content |
|---|---|
| [contracts/prompt.md](contracts/prompt.md) | The task (Section 3.3). The same for every driver |
| `firmware/target/adapters/<driver>/adapter.c` | Which calls and callbacks the contract is about |
| Zephyr drivers: `zephyr/include/zephyr/drivers/<api>.h` | Documentation of the driver interface: `uart.h`, `spi.h`, `can.h`, `counter.h` or `dma.h` |
| HAL drivers: `src/stm32l4xx_hal_<module>.c` | Documentation of the functions and callbacks |
| HAL drivers: `include/stm32l4xx_hal_def.h` | Status codes |
| `hal-dma` only: `include/stm32l4xx_hal_dma.h` | Documentation of the callbacks |

The documentation comes with the sources of Section 2.1 and lies below `$WS`, the HAL files in `modules/hal/stm32/stm32cube/stm32l4xx/drivers`. `contracts/drivers.json` holds the exact paths of each driver.

`python -m host.contracts prompt <driver>` joins all files into one text. It leaves out function bodies and internal (static) functions, so the model sees the documentation and not the code.

### 3.3 Prompt

````markdown
# Task

Write the contract of one driver interface: what its documentation promises to the caller. A test bench calls the driver at chosen moments on the real chip and compares every return value and every notification with this contract.

Below you find the adapter, the C file through which the bench calls the driver, and the documentation of the driver: its header or source file without the code.

# Rules

1. Take every value from the documentation. The adapter only shows which calls and notifications are used. Do not use anything you know about this driver or about drivers in general.
2. Write `null` if no sentence of the documentation states the value for this call. That a code, a state or a name exists states nothing about a call. Only `ok` is always needed: if nothing else is said, it is the success code of the return type.
3. Give a quotation for every value that is not `null`: the shortest text that shows the value to a reader, copied exactly from the documentation. Join two passages with ` ... `.

# Terms

- Request: the work that the driver does after a call has returned. It is open from the call that accepts it until the driver reports its end.
- Start: a call that opens a request.
- Stop: a call that ends the open requests early.
- Notification: a letter that the adapter passes to `bench_note`. `HAL_NOTE('C', f, type)` defines the callback `f`, which passes on `C`.

# Fields

| Field | Value |
|---|---|
| `calls` | One entry for each element of `adapter_calls`, in the same order |
| `name` | The driver function that the call is about |
| `type` | `"start"` or `"stop"` |
| `ok` | Return value that accepts the call |
| `full` | Start: return value when the driver can take no more requests |
| `idle` | Stop: return value when no request is open |
| `reports` | Stop: how the caller learns that the requests have ended. `"request"`: one notification for each request that was open. `"stop"`: one notification for each accepted stop, also when no request was open. `"return"`: no notification, the requests have ended when the call returns |
| `whole` | Letters that mean: all data of a request was transferred |
| `cut` | Letters that mean: a request ended early, because it was stopped or failed |
| `capacity` | Number of requests that can be open at the same time |

Write return values as numbers, for example `-16` for `-EBUSY`. Leave a letter out of `whole` and `cut` if it does not end a request of this adapter.

# Answer

Answer with one JSON object and nothing else. This is the form, for an invented driver:

```json
{
  "calls": [
    {"name": "tape_write", "type": "start", "ok": 0, "full": -11,
     "quotes": {"ok": "@retval 0 Writing has started.", "full": "@retval -EAGAIN The tape is still busy."}},
    {"name": "tape_cancel", "type": "stop", "ok": 0, "idle": null, "reports": "return",
     "quotes": {"ok": "@retval 0 The block is dropped.", "reports": "The tape has stopped when the function returns."}}
  ],
  "whole": "D", "cut": "F", "capacity": 1,
  "quotes": {"whole": "TAPE_DONE: the block is on the tape.", "cut": "TAPE_FAILED: writing ended early.", "capacity": "The tape takes one block at a time."}
}
```
````

The adapter and the documentation follow, each under its own heading.

### 3.4 Generate and check a contract

1. Write the input for the model:

```bash
python -m host.contracts prompt hal-usart-tx > runs/prompt.txt
```

2. Give `runs/prompt.txt` to the model in a new conversation, with no other file and no web access. Save the answer as `contracts/hal-usart-tx.json`.

3. Check the form of the answer, and that every quotation stands in the documentation:

```bash
python -m host.contracts check hal-usart-tx      # hal-usart-tx: ok
```

4. Run the driver with all calls far apart. An alarm here is a fault of the contract or of the adapter, not a timing problem:

```bash
python -m host.campaign hal-usart-tx-1.13.5 --method calm --cases 20 --rounds 10 --out runs/calm
python -m host.report runs/calm                  # Oracle: 0 rounds
```

5. If there is an alarm, print the round with `python -m host.audit runs/calm/<log>` and send it to the model in the same conversation. Then repeat steps 3 and 4:

```text
With all calls far apart, so that they cannot disturb each other, the driver did this:

<the round>

The last line is the promise of your contract that the test bench found broken. Read the
documentation again. If it allows what the driver did, correct the contract. If it forbids it,
leave the contract as it is. Answer with the whole JSON object and nothing else.
```

The contracts in this repository were written by Claude Fable 5.2 (`claude-fable-5-2`) on 2026-12-17, in one new conversation for each driver. Two of their 133 values were changed later: `reports` of `hal-qspi-rx`, by the model in step 5, and `reports` of `hal-i2c-rx`, in the audit of Section 5.3.

## 4. Run the fuzzing

Only one program can use the board at a time.

### 4.1 One driver

```bash
python -m host.campaign hal-usart-tx-1.13.5 --out runs/first    # flashes the image, 7200 rounds, about 3 minutes
python -m host.report runs/first
```

### 4.2 All results

33 images, about 1 hour and 40 minutes:

```bash
python -m host.campaign $(basename -s .hex firmware/images/*.hex) --out runs/all
python -m host.report runs/all
```

### 4.3 Comparison with random moments

```bash
python -m host.campaign hal-usart-tx-1.13.5 --method search random --seed 1 2 3 --out runs/compare
python -m host.report runs/compare
```

### 4.4 Options

| Option | Default | Meaning |
|---|---|---|
| `--method` | `search` | `search`: the method of this tool. `random`: any moment. `order`, `took`: the search with one of its two signs. `calm`: all calls far apart |
| `--seed` | `1` | Selects the test cases. With the same seed every method gets the same cases |
| `--cases` | `120` | Number of test cases |
| `--rounds` | `60` | Rounds for each test case |
| `--out` | `runs/campaign` | Folder for the logs |

Several builds, methods and seeds can stand in one command. Finished logs are kept, so the same command continues after a stop. If a campaign stops with `the serial bridge took no data`, unplug the board, plug it in and start the same command again.

## 5. Results and audit

### 5.1 Logs

Each build, method and seed gives one file, `<build>.<method>.<seed>.jsonl`, with one JSON object on each line. The first line names the campaign:

```json
{"build": "hal-usart-tx-1.13.5", "method": "search", "seed": 1, "cases": 120, "rounds": 60, "image_sha256": "..."}
```

Every other line is one round:

```json
{"case": 0, "varied": 2, "speed": 921600, "steps": [[0, 2, 0], [0, 46, 18365], [1, 0, 38203], [0, 2, 39130], [0, 8, 83403]], "reply": "R 39 5 31 596 0 18971 19225 0 57436 57849 0 96989 97518 0 180934 181188 0 0 5 C -1 -1 2183 A -1 -1 57745 O -1 -1 59392 C -1 -1 99120 C -1 -1 188296"}
```

| Field | Meaning |
|---|---|
| `case` | Number of the test case |
| `varied` | Index of the call whose gap changes from round to round |
| `speed` | Clock rate of the peripheral in Hz |
| `steps` | The calls: index in `calls` of the contract, size in data units, gap after the return of the call before in CPU cycles of 12.5 ns. The last call is one more request long after the others |
| `reply` | Raw answer of the board, `null` if the firmware no longer answers: round number, number of calls; start, return and return value of each call; number of lost notifications, number of notifications; letter, request, amount and time of each notification. Times are CPU cycles, `-1` means "not given" |

### 5.2 Report

`python -m host.report <folder>...` judges the raw logs and prints one line for each build and method:

```text
| Build | Method | Rounds | Crash, hang, timeout: rounds | Oracle: rounds | Oracle: cases | Broken promises |
| hal-usart-tx-1.13.5 | search | 7200 | 0 | 33 | 12 of 120 | end: reported without an open request (33) |
| hal-usart-tx-1.13.5.p1 | search | 7200 | 0 | 0 | 0 of 120 |  |
```

| Column | Meaning |
|---|---|
| Crash, hang, timeout | Rounds in which the firmware no longer answers, the driver refuses the last request, or an accepted call is never reported. This check is the baseline |
| Oracle: rounds | Rounds with an alarm: a broken promise of the contract, or no answer |
| Oracle: cases | Test cases with at least one such round |
| Broken promises | Each kind with its number of rounds, explained in [docs/method.md](docs/method.md#oracle) |

After a change of a contract the same logs can be judged again.

### 5.3 Audit an alarm

1. Print one round of each kind of alarm as a timeline, followed by the contract:

```bash
python -m host.audit runs/first/hal-usart-tx-1.13.5.search.1.jsonl
```

```text
hal-usart-tx-1.13.5, line 40: 921600 Hz, 86.8056 cycles per clock
     cycle  call
        31  1  HAL_USART_Transmit_DMA, 2 units
       596  1  returns 0
      1767       call 1 cannot be complete before this
      2183       notification C
     18971  2  HAL_USART_Transmit_DMA, 46 units
     19225  2  returns 0
     57436  3  HAL_USART_Abort_IT
     57745       notification A
     57849  3  returns 0
     58902       call 2 cannot be complete before this
     59392       notification O
     96989  4  HAL_USART_Transmit_DMA, 2 units
     97518  4  returns 0
     98725       call 4 cannot be complete before this
     99120       notification C
    180934  5  HAL_USART_Transmit_DMA, 8 units
    181188  5  returns 0
    187878       call 5 cannot be complete before this
    188296       notification C
  -> end: reported without an open request

firmware/target/adapters/hal-usart-tx/adapter.c
  HAL_NOTE('C', HAL_USART_TxCpltCallback, USART_HandleTypeDef)
  HAL_NOTE('A', HAL_USART_AbortCpltCallback, USART_HandleTypeDef)
  HAL_NOTE('E', HAL_USART_ErrorCallback, USART_HandleTypeDef)
  HAL_NOTE('O', HAL_USART_RxCpltCallback, USART_HandleTypeDef)
  HAL_NOTE('O', HAL_USART_TxRxCpltCallback, USART_HandleTypeDef)
contracts/hal-usart-tx.json
  HAL_USART_Abort_IT: reports = "stop"
      "This procedure performs following operations : ... At abort completion, call user abort complete callback"
      stm32l4xx_hal_usart.c:2042, stm32l4xx_hal_usart.c:2047
  ...
```

Here call 3 aborts the transfer of call 2, and `A` reports its end. Then the same transfer ends a second time, with `O`.

2. Answer the questions in this order. A problem of the driver passes all of them:

| Question | How to check | If not |
|---|---|---|
| Does the documentation say what the contract says? | Read the quotation at its `file:line` | Correct the contract, judge the logs again |
| Does the driver keep the promise when the calls are far apart? | `--method calm` (Section 3.4) | No timing problem: check the contract and the adapter |
| Does the alarm come back at the same gaps? | `python -m host.sweep <log> <line>` repeats the round with the gap moved cycle by cycle, and lists the gaps with an alarm | Do not count it |
| Does a change of the driver alone remove it? | Write the smallest patch, build it (Section 2.3), then `python -m host.sweep <log> <line> --build <patched build>` and a campaign on the patched build | Look for the cause elsewhere |

3. Count the causes. One problem is one patch: the smallest change of the driver that removes its alarms. With all patches of a driver no alarm is left. The precision is the number of problems divided by the number of causes of alarms.

### 5.4 Confirm a problem without this tool

The program in `firmware/minimal` holds one driver of ST's HAL 1.13.6 and ST's start-up code, and nothing else. It starts a transfer, aborts it after a gap, aborts again and starts the next transfer, with 8000 gaps in steps of one CPU cycle. Drivers: `uart`, `usart`, `irda`, `smartcard`, `spi`, `i2c`, `qspi`.

```bash
firmware/minimal/build.sh usart 1.13.6
firmware/minimal/build.sh usart 1.13.6.p1 patches/hal-usart-tx-1.diff
python -m host.minimal usart-1.13.6 usart-1.13.6.p1             # about 1 minute for each build
```

The output lists each course of events with its number of rounds. The released driver has rounds with `AO,A|T`: aborted, and then another callback for the same transfer. The patched driver has none.

### 5.5 Record a problem

| What | Place |
|---|---|
| The smallest change, with its cause in the first lines | `patches/<driver>-<number>.diff` |
| The images with and without it | `firmware/images`, with a line in its `build.sh` and in `configs/target.sha256` |
| Function, what goes wrong, seen by the crash, hang and timeout check or not, public report | [docs/findings.md](docs/findings.md) |

## 6. Add a driver

1. **Adapter.** Copy the most similar folder of `firmware/target/adapters` to `firmware/target/adapters/<driver>` and change it. It implements [adapter.h](firmware/target/core/adapter.h):
   - `adapter_calls`: a call makes only the driver's own calls, without register checks and without critical sections.
   - `bench_note` in every callback that reports the end of a request, also in callbacks that should never come.
   - `adapter_init` and `adapter_speed`: pins, clocks, interrupts, clock rate. If a stopped transfer can leave an attached device in the middle of its answer, reset the device.
   - A `hal-` adapter is one file and uses `adapters/hal.h`; a new HAL module needs its line in `adapters/hal.Kconfig`. A Zephyr adapter also has `prj.conf` and `app.overlay`.
2. **Sources.** A driver from another repository needs a line in `firmware/sources.sh`.
3. **Test range.** Add the driver to `contracts/drivers.json` (Section 3.1).
4. **Build.** `firmware/target/build.sh <driver> <version>`
5. **Contract.** Generate and check it, with the calm run (Section 3.4).
6. **Fuzzing and audit.** Sections 4.1 and 5.
7. **Records.** Add the driver to Section 2.2, its images to `firmware/images` with a line in `build.sh` there and in `configs/target.sha256`, and the result to `docs/findings.md`. `python -m pytest -q tests` checks that nothing is missing.
