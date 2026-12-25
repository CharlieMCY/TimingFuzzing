/* Stand-in for firmware/target/core/probe.h in the host build of the core
 * (tests/test_firmware_core.py): the cycle counter, the interrupt mask and the
 * marker of tests/core/shim.c.
 */
#ifndef PROBE_H
#define PROBE_H

#include <stdint.h>

static inline void probe_init(void)
{
}

uint32_t probe_cycle(void);
uint32_t probe_mask(void);
void probe_unmask(uint32_t mask);
void probe_edge(uint32_t level, uint32_t *first, uint32_t *second);

#endif
