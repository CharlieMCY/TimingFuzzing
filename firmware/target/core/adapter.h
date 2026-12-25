/* What an adapter adds for one driver: its calls, and what the driver tells.
 * Everything else of the target firmware is the same for every driver.
 */
#ifndef ADAPTER_H
#define ADAPTER_H

#include <stdint.h>

#define ADAPTER_SIZE_MAX 256u /* largest size of a request, in data units */

/* One call of the driver. `data` holds ADAPTER_SIZE_MAX bytes and stays valid;
 * `size` is the size of the request in data units, 0 for a call that asks for
 * none. Returns the return value of the call as one number (docs/contract.md),
 * or ADAPTER_NOT_MADE if the adapter has not made the call.
 */
typedef int32_t (*adapter_call)(uint8_t *data, uint32_t size);

#define ADAPTER_NOT_MADE INT32_MIN

/* In the order of `calls` in contracts/drivers.json. */
extern const adapter_call adapter_calls[];
extern const unsigned adapter_call_count;

/* Both return 0 on success. The core calls adapter_init() once, and
 * adapter_speed() before a round with another speed than the round before:
 * the clock rate of the peripheral in Hz.
 */
int adapter_init(void);
int adapter_speed(uint32_t hz);

/* The core calls it before every round: the adapter clears what it keeps of
 * the round before.
 */
void adapter_round(void);

/* The adapter passes on each notification of the driver that the contract
 * names. `name`: its name in the contract, a string that stays where it is;
 * `data`: the buffer of the request that the notification names, or 0;
 * `amount`: the number of data units that it reports, or -1.
 *
 * core_note() is the last thing that the adapter does in a callback of the
 * driver: the core can make the next call of the round in it. If one callback
 * tells several things, all but the last go to core_also().
 */
void core_note(const char *name, const void *data, int32_t amount);
void core_also(const char *name, const void *data, int32_t amount);

#endif
