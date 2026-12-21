/* Observer board: control serial port and capture pins.
 * Apollo STM32F767 or STM32H743, chosen by the PART define. */
#ifndef BOARD_H
#define BOARD_H

#include <stdint.h>

#include "proto.h"

#if defined(STM32F767xx)
#include "stm32f7xx.h"
#define BOARD_CHIP "f767"
#elif defined(STM32H743xx)
#include "stm32h7xx.h"
#define BOARD_CHIP "h743"
#else
#error "Define STM32F767xx or STM32H743xx"
#endif

/* USART1 at 921600 8N1 on PA9 (TX) and PA10 (RX). PC6 to PC9 as inputs of TIM3
 * channels 1 to 4, without pulls until board_pulls() sets them. The
 * F767 runs its buses at 192 MHz from the crystal of the board, the H743 at
 * 64 MHz from its internal oscillator, as after a reset. */
void board_init(void);

/* Polls USART1 once and clears a receive error. Returns PROTO_RX_* flags; with
 * PROTO_RX_BYTE, *byte holds the byte. With both flags, the byte arrived with
 * the error or before it. */
unsigned board_rx(uint8_t *byte);

/* Sends one byte; waits while the transmit register is full. */
void board_tx(uint8_t byte);

/* Levels of the capture inputs: bit 0 PC6 (channel 1) to bit 3 PC9 (channel 4). */
unsigned board_pins(void);

/* Pulls the inputs in `channels` to a level, up for those in `high` and down
 * for the others, and takes the pull from all other inputs. Bits as in
 * board_pins().
 */
void board_pulls(unsigned channels, unsigned high);

#endif
