/* CMSIS-Driver SPI: 0 Send, 1 Control with ARM_SPI_ABORT_TRANSFER, 2 GetStatus.
 * Device Driver_SPI2, as master. C is ARM_SPI_EVENT_TRANSFER_COMPLETE, E is
 * ARM_SPI_EVENT_DATA_LOST, ARM_SPI_EVENT_MODE_FAULT or both, O is any other event.
 * If one call of the callback brings several letters, they come in this order. No
 * event names a request or an amount. Send and Control return the return value of
 * the driver, GetStatus returns the flag busy.
 *
 * Not made: Send while an earlier operation has neither ended nor been aborted.
 * "During the operation it is not allowed to call this function or any other data
 * transfer function again."
 */
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>

#include "Driver_SPI.h"

#include "../../stacks/cmsis/cmsis.h"

#define FAULTS (ARM_SPI_EVENT_DATA_LOST | ARM_SPI_EVENT_MODE_FAULT)

extern ARM_DRIVER_SPI Driver_SPI2;

/* Buffer of the operation that has neither ended nor been aborted, or NULL */
static _Atomic(const uint8_t *) running;

/* In one step, because a callback, and a call in it, can come at any time */
static bool change_running(const uint8_t *from, const uint8_t *to)
{
	return atomic_compare_exchange_strong(&running, &from, to);
}

static void on_event(uint32_t event)
{
	char letters[3];
	unsigned count = 0;

	if (event & ARM_SPI_EVENT_TRANSFER_COMPLETE) {
		letters[count++] = 'C';
	}
	if (event & FAULTS) {
		letters[count++] = 'E';
	}
	if (count == 0 || (event & ~(ARM_SPI_EVENT_TRANSFER_COMPLETE | FAULTS))) {
		letters[count++] = 'O';
	}
	/* ARM_SPI_EVENT_DATA_LOST alone is not documented as an end */
	if (event & (ARM_SPI_EVENT_TRANSFER_COMPLETE | ARM_SPI_EVENT_MODE_FAULT)) {
		running = NULL;
	}
	for (unsigned i = 0; i < count - 1; i++) {
		bench_also(letters[i], NULL, -1);
	}
	bench_note(letters[count - 1], NULL, -1);
}

static int32_t send(uint8_t *data, uint32_t size)
{
	int32_t rc;

	if (!change_running(NULL, data)) {
		return REFUSED;
	}
	rc = Driver_SPI2.Send(data, size);
	if (rc < ARM_DRIVER_OK) {
		change_running(data, NULL);
	}
	return rc;
}

static int32_t abort_transfer(uint8_t *data, uint32_t size)
{
	/* A callback can start the next one while Control runs */
	const uint8_t *aborted = running;
	int32_t rc = Driver_SPI2.Control(ARM_SPI_ABORT_TRANSFER, 0);

	if (rc >= ARM_DRIVER_OK) {
		change_running(aborted, NULL);
	}
	return rc;
}

static int32_t get_status(uint8_t *data, uint32_t size)
{
	return Driver_SPI2.GetStatus().busy;
}

const adapter_call adapter_calls[] = { send, abort_transfer, get_status };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

void adapter_round(void)
{
	running = NULL;
}

/* The build sets up pins, DMA and interrupts; adapter_speed makes the settings */
int adapter_init(void)
{
	if (Driver_SPI2.Initialize(on_event) < ARM_DRIVER_OK ||
	    Driver_SPI2.PowerControl(ARM_POWER_FULL) < ARM_DRIVER_OK) {
		return -1;
	}
	return 0;
}

int adapter_speed(uint32_t hz)
{
	uint32_t settings = ARM_SPI_MODE_MASTER | ARM_SPI_CPOL0_CPHA0 |
			    ARM_SPI_DATA_BITS(8) | ARM_SPI_MSB_LSB |
			    ARM_SPI_SS_MASTER_UNUSED;

	return Driver_SPI2.Control(settings, hz) < ARM_DRIVER_OK ? -1 : 0;
}
