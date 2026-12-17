/* What an adapter adds for one driver: its calls and its notifications.
 * Everything else is the same for every driver.
 */
#ifndef ADAPTER_H
#define ADAPTER_H

#include <stdint.h>

#define ADAPTER_SIZE_MAX 64u

/* One call of the driver. `data` holds ADAPTER_SIZE_MAX bytes, stays valid and
 * names the request; `size` is in data units of the contract, 0 for a stop.
 * Returns the return value of the driver.
 */
typedef int32_t (*adapter_call)(uint8_t *data, uint32_t size);

/* In the order of the contract (contracts/<driver>.json). */
extern const adapter_call adapter_calls[];
extern const unsigned adapter_call_count;

/* Both return 0 on success. The speed is the clock rate of the peripheral. */
int adapter_init(void);
int adapter_speed(uint32_t hz);

/* The adapter passes on every notification that ends a request. `data`: the
 * buffer it names, or 0; `amount`: the units it reports, or -1.
 */
void bench_note(char kind, const void *data, int32_t amount);

#endif
