/* What the core needs from the program around it: the control port. The
 * frameworks give it in their own way; firmware/target/bare gives it without a
 * framework.
 */
#ifndef BOARD_H
#define BOARD_H

#include <stdint.h>

#define BOARD_CPU_HZ 80000000u

/* One poll of the control port: PROTO_RX_* flags (proto.h), and the byte if one arrived. */
unsigned board_rx(uint8_t *byte);
void board_tx(uint8_t byte);

/* Serves the control port for ever. The program calls it once the clock and the
 * control port are set up.
 */
void core_run(void);

#endif
