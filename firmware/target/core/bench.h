/* Target firmware core: the bench protocol on the control port and the
 * marker. It does not depend on the driver framework of the build.
 */
#ifndef BENCH_H
#define BENCH_H

#include <stdint.h>

struct bench_config {
	const char *build;         /* build name, for example zephyr-uart-fixed */
	uint32_t cpu_hz;           /* CPU clock */
	uint32_t control_clock_hz; /* USART1 kernel clock, PCLK2 */
};

/* Runs the bench. Does not return. */
void bench_main(const struct bench_config *config);

#endif
