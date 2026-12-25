/* No driver: one call that takes 64 cycles for each data unit of its size and
 * returns 0. With it the core runs alone, as for the calibration of the
 * alignment (docs/alignment.md).
 */
#include "adapter.h"
#include "probe.h"

static int32_t pass(uint8_t *data, uint32_t size)
{
	uint32_t start = probe_cycle();

	(void)data;
	while ((uint32_t)(probe_cycle() - start) < 64u * size) {
	}
	return 0;
}

int adapter_init(void)
{
	return 0;
}

int adapter_speed(uint32_t hz)
{
	(void)hz;
	return 0;
}

void adapter_round(void)
{
}

const adapter_call adapter_calls[] = { pass };
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);
