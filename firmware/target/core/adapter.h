/* What an adapter adds for one driver: its calls and its notifications.
 * Everything else is the same for every driver.
 */
#ifndef ADAPTER_H
#define ADAPTER_H

#include <stdint.h>

#define ADAPTER_SIZE_MAX 256u
#define ADAPTER_REQUESTS 9u /* most calls in one round */

/* One call of the driver. `data` holds ADAPTER_SIZE_MAX bytes, stays valid and
 * names the request; `size` is in data units of the contract, 0 for a call that
 * starts nothing. Returns the return value of the driver. A call can come from the
 * main program, also with interrupts masked, and from a callback of the driver,
 * also while a start runs.
 */
typedef int32_t (*adapter_call)(uint8_t *data, uint32_t size);

/* What an adapter returns for a call that it has not made, because the
 * documentation forbids the call now or does not say what it does: a value that
 * no driver returns.
 */
#define REFUSED (-1000)

/* In the order of the contract (contracts/<driver>.json). */
extern const adapter_call adapter_calls[];
extern const unsigned adapter_call_count;

/* Both return 0 on success. The speed is the clock rate of the peripheral. */
int adapter_init(void);
int adapter_speed(uint32_t hz);

/* The bench calls it before every round. An adapter that keeps records of its
 * own defines it and clears them here; the others leave it out.
 */
void adapter_round(void);

/* The adapter passes on every notification that ends a request. `data`: the
 * buffer it names, or 0; `amount`: the units it reports, or -1. It is the last
 * thing that the adapter does in the callback: the bench can make the next call
 * of the driver in it. If one callback tells several things, all but the last go
 * to bench_also().
 */
void bench_note(char kind, const void *data, int32_t amount);
void bench_also(char kind, const void *data, int32_t amount);

/* Number of the request that `data` names, from 0 to ADAPTER_REQUESTS - 1. */
unsigned bench_request(const void *data);

#endif
