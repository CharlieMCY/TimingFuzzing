/* What the core needs from the program around it: a clock of CORE_HZ for the
 * processor and for the buses, and the control port (control.c). Each
 * framework starts in its own way (firmware/target/stacks); firmware/target/bare
 * starts without a framework.
 */
#ifndef CONTROL_H
#define CONTROL_H

#include <stdint.h>

#define CORE_HZ 80000000u

/* Sets up the control port. */
void control_init(void);

/* One poll of the control port: PROTO_RX_* flags (proto.h), and the byte if one arrived. */
unsigned control_rx(uint8_t *byte);
void control_tx(uint8_t byte);

/* Serves the control port for ever. The program calls it once the clock and the
 * control port are set up.
 */
void core_run(void);

#endif
