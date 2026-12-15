/* Control port: USART1 at 115200 8N1 on PA9 (TX) and PA10 (RX), driven by
 * registers. It never uses the driver under test.
 */
#ifndef CONTROL_H
#define CONTROL_H

#include <stdint.h>

#include "proto.h"

/* clock_hz: USART1 kernel clock, PCLK2. */
void control_init(uint32_t clock_hz);

/* Polls USART1 once and clears a receive error. Returns PROTO_RX_* flags; with
 * PROTO_RX_BYTE, *byte holds the byte. With both flags, the byte arrived with
 * the error or before it.
 */
unsigned control_rx(uint8_t *byte);

/* Sends one byte; waits while the transmit register is full. */
void control_tx(uint8_t byte);

#endif
