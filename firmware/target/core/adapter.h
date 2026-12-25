/* What an adapter adds for one driver: its calls. Everything else of the target
 * firmware is the same for every driver.
 */
#ifndef ADAPTER_H
#define ADAPTER_H

#include <stdint.h>

#define ADAPTER_SIZE_MAX 256u /* largest size of a request, in data units */

/* One call of the driver. `data` holds ADAPTER_SIZE_MAX bytes and stays valid;
 * `size` is the size of the request in data units, 0 for a call that asks for
 * none. Returns the return value of the call as one number (docs/contract.md).
 */
typedef int32_t (*adapter_call)(uint8_t *data, uint32_t size);

/* In the order of `calls` in contracts/drivers.json. */
extern const adapter_call adapter_calls[];
extern const unsigned adapter_call_count;

#endif
