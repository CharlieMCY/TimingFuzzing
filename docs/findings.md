# Findings

Problems that the tool found with the method of [method.md](method.md). Target STM32L496, Zephyr commit `ccf07d45`, STM32Cube HAL for the STM32L4 1.13.5, one campaign of 7200 rounds per driver (`--method search --seed 1`).

## Problems per driver

| Peripheral | Stack | Adapter | Crash, hang, timeout check | This tool |
|---|---|---|---|---|
| UART | Zephyr | `zephyr-uart-tx` | 2 | 3 |
| UART | HAL | `hal-uart-tx` | 0 | 1 |
| USART, synchronous | HAL | `hal-usart-tx` | 0 | 1 |
| IrDA | HAL | `hal-irda-tx` | 0 | 1 |
| Smartcard | HAL | `hal-smartcard-tx` | 0 | 1 |
| SPI | HAL | `hal-spi-tx`, `hal-spi-txrx` | 1 | 3 |
| I2C | HAL | `hal-i2c-rx` | 3 | 3 |
| Quad-SPI | HAL | `hal-qspi-rx` | 0 | 1 |
| CAN | HAL | `hal-can-tx` | 0 | 0 |
| ADC | HAL | `hal-adc` | 0 | 0 |
| DMA | HAL | `hal-dma` | 0 | 0 |
| DMA2D | HAL | `hal-dma2d` | 0 | 0 |
| SPI | Zephyr | `zephyr-spi` | 0 | 0 |
| CAN | Zephyr | `zephyr-can-tx` | 0 | 0 |
| Counter | Zephyr | `zephyr-counter` | 0 | 0 |
| DMA | Zephyr | `zephyr-dma` | 0 | 0 |
| **Total** | | 17 adapters | **6** | **14** |

One problem is one patch in [patches](../patches): the smallest change of the driver that removes its alarms. With all patches of a driver no alarm is left.

The check in the fourth column is the baseline, on the same rounds: a dead firmware, a driver that refuses the last request, or an accepted call that is never reported.

## Audit of the alarms

| | Number |
|---|---|
| Causes of alarms | 15 |
| Problems of a driver | 14 |
| Wrong reading of the documentation in a contract | 1: `reports` of `hal-i2c-rx` |
| Fault of an adapter or of the firmware core | 0 |

A second abort is accepted while the first one is still running, and both share one callback. The contract asked for one callback for each abort; the documentation leaves this open. The contract is corrected, and all numbers here are with the corrected contract.

## Problems

| Problem | Function | What goes wrong | Check | Public report |
|---|---|---|---|---|
| Fixed in `ccf07d45` | `uart_stm32_dma_tx_cb` | A second request is accepted while the first is still being sent, and one of the two is never reported | yes | fixed |
| [zephyr-uart-tx-1](../patches/zephyr-uart-tx-1.diff) | `uart_stm32_async_tx` | The end of an earlier byte reports a new request as done with 0 bytes. A later request can be refused | yes | none found |
| [zephyr-uart-tx-2](../patches/zephyr-uart-tx-2.diff) | `uart_stm32_async_tx_abort` | An aborted request is also reported as done | no | pull request 120833, open |
| [hal-uart-tx-1](../patches/hal-uart-tx-1.diff) | `HAL_UART_AbortTransmit_IT` | A request is reported aborted and later also complete | no | none found |
| [hal-usart-tx-1](../patches/hal-usart-tx-1.diff) | `HAL_USART_Abort_IT` | The same | no | none found |
| [hal-irda-tx-1](../patches/hal-irda-tx-1.diff) | `HAL_IRDA_AbortTransmit_IT` | The same | no | none found |
| [hal-smartcard-tx-1](../patches/hal-smartcard-tx-1.diff) | `HAL_SMARTCARD_AbortTransmit_IT` | The same | no | none found |
| [hal-spi-tx-1](../patches/hal-spi-tx-1.diff) | `HAL_SPI_Abort_IT` | A request is reported complete and aborted, and the abort returns `HAL_ERROR`. In full duplex an accepted abort can stay without a report | yes | none found |
| [hal-spi-tx-2](../patches/hal-spi-tx-2.diff) | `HAL_SPI_Abort_IT` | The same, from another cause: a write to `CR2` takes back a change of the interrupt | no | none found |
| [hal-spi-txrx-1](../patches/hal-spi-txrx-1.diff) | `HAL_SPI_Abort_IT` | Full duplex: the finished transmit DMA is taken for an error. A later abort returns `HAL_ERROR` although it succeeds, and the caller can be blocked for 100 ms | no | none found |
| [hal-i2c-rx-1](../patches/hal-i2c-rx-1.diff) | `HAL_I2C_Master_Abort_IT` | An interrupt during the call is never served and the firmware freezes, or the driver stays in its abort state for ever | yes | none found |
| [hal-i2c-rx-2](../patches/hal-i2c-rx-2.diff) | `HAL_I2C_Master_Abort_IT` | An abort while the address is being sent is never reported. At the end of the address it is reported, but after the next abort transfers are reported complete one byte too early | yes | none found |
| [hal-i2c-rx-3](../patches/hal-i2c-rx-3.diff) | `I2C_ITMasterCplt` | A late stop ends the next transfer after its address, and that transfer is never reported | yes | none found |
| [hal-qspi-rx-1](../patches/hal-qspi-rx-1.diff) | `HAL_QSPI_Abort_IT` | One abort is reported twice | no | none found |

The UART, USART, IrDA and smartcard drivers contain the same mistake, each in its own source file. Public reports were searched on 2026-12-17.

## Alarms with and without the patches

Rounds with an alarm (a broken promise or a dead firmware) out of 7200, with the patches added one after the other:

| Build | Released | 1 patch | 2 patches | 3 patches |
|---|---|---|---|---|
| `zephyr-uart-tx-before` | 2216 | | | |
| `zephyr-uart-tx-fixed` | 2212 | 1168 | 0 | |
| `hal-uart-tx-1.13.5` | 8 | 0 | | |
| `hal-usart-tx-1.13.5` | 33 | 0 | | |
| `hal-irda-tx-1.13.5` | 2 | 0 | | |
| `hal-smartcard-tx-1.13.5` | 34 | 0 | | |
| `hal-spi-tx-1.13.5` | 53 | 10 | 0 | |
| `hal-spi-txrx-1.13.5` | 574 | 376 | 368 | 0 |
| `hal-i2c-rx-1.13.5` | 459 | 403 | 103 | 0 |
| `hal-qspi-rx-1.13.5` | 47 | 0 | | |

In the drivers without an alarm the calls did meet running transfers: 2186 to 4142 stops per campaign. Zephyr SPI has no stop.

## Without Zephyr and without this tool

The program in `firmware/minimal` holds one driver of ST's HAL 1.13.6, the newest version, and ST's start-up code. It starts a transfer, aborts it and starts the next one, with 8000 gaps in steps of one CPU cycle (README Section 5.4). The last two columns are the rounds with the problem, without its patch and with it. Patches with a lower number are in both.

| Problem | Wrong course of events | Without | With |
|---|---|---|---|
| `hal-uart-tx-1` | Aborted, then complete | 36 | 0 |
| `hal-usart-tx-1` | Aborted, then "transmit and receive complete" | 63 | 0 |
| `hal-irda-tx-1` | Aborted, then complete | 36 | 0 |
| `hal-smartcard-tx-1` | Aborted, then complete | 45 | 0 |
| `hal-spi-tx-1` | An accepted abort is not reported, an abort returns `HAL_ERROR` although it succeeds, or the caller is blocked for 100 ms | 200 | 8 |
| `hal-spi-tx-2` | Complete, then aborted with `HAL_ERROR` | 8 | 0 |
| `hal-spi-txrx-1` | The next abort, with nothing running, returns `HAL_ERROR` | 965 | 0 |
| `hal-i2c-rx-1` | The program is blocked, or the driver stays busy after a complete transfer | 64 | 0 |
| `hal-i2c-rx-2` | The abort is never reported, and the driver stays busy | 1695 | 0 |
| `hal-i2c-rx-3` | The next transfer is never reported | 92 | 0 |
| `hal-qspi-rx-1` | One abort is reported twice | 49 | 0 |
