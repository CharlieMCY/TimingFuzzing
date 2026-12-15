/* Observer board: control serial port and capture pins.
 * Apollo STM32F767 or STM32H743, chosen by the PART define. */
#ifndef BOARD_H
#define BOARD_H

#include <stdint.h>

#if defined(STM32F767xx)
#include "stm32f7xx.h"
#define BOARD_CHIP "f767"
#elif defined(STM32H743xx)
#include "stm32h7xx.h"
#define BOARD_CHIP "h743"
#else
#error "Define STM32F767xx or STM32H743xx"
#endif

/* board_rx() result bits */
#define BOARD_RX_BYTE  1u /* a byte was read */
#define BOARD_RX_ERROR 2u /* overrun, framing, noise or parity error; now cleared */

/* USART1 at 115200 8N1 on PA9 (TX) and PA10 (RX). PC6 input with pull-up,
 * PC7 input with pull-down. Keeps the reset clock: HSI, no prescalers. */
void board_init(void);

/* Polls USART1 once. Returns BOARD_RX_* bits; with BOARD_RX_BYTE, *byte holds
 * the byte. With both bits, the byte arrived with the error or before it. */
unsigned board_rx(uint8_t *byte);

/* Sends one byte; waits while the transmit register is full. */
void board_tx(uint8_t byte);

/* Levels of the capture inputs: bit 0 PC6 (channel 1), bit 1 PC7 (channel 2). */
unsigned board_pins(void);

#endif
