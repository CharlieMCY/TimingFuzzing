/* Adapter of the SPI driver of the pack CMSIS-Driver_STM32 for SPI2, Driver_SPI2:
 * master, clock polarity 0 and phase 0, 8 data bits, the highest bit first,
 * slave select not used.
 *
 * Calls:
 * - ARM_SPI_Send is Driver_SPI2.Send(data, size): size items of uint8_t from
 *   the buffer. The number is the status code that it returns.
 * - ARM_SPI_Control(ARM_SPI_ABORT_TRANSFER) is
 *   Driver_SPI2.Control(ARM_SPI_ABORT_TRANSFER, 0). The number is the status
 *   code that it returns.
 * - ARM_SPI_GetStatus: busy is Driver_SPI2.GetStatus(). The number is 1 if
 *   the field busy of the status is set, 0 if not.
 *
 * Notifications: spi_event() is the callback that Driver_SPI2.Initialize
 * registers. Its parameter is a mask of events.
 * - ARM_SPI_EVENT_TRANSFER_COMPLETE: the bit ARM_SPI_EVENT_TRANSFER_COMPLETE
 *   is set in the mask.
 * - ARM_SPI_EVENT_MODE_FAULT: the bit ARM_SPI_EVENT_MODE_FAULT is set in the
 *   mask.
 * The mask tells neither the request nor a number of items: core_note() gets
 * the buffer 0 and the amount -1. If both bits are set,
 * ARM_SPI_EVENT_TRANSFER_COMPLETE goes to core_also(). The bit
 * ARM_SPI_EVENT_DATA_LOST is not passed on.
 *
 * Calls not made: ARM_SPI_Send while a send that the driver has accepted is
 * open for the adapter: until spi_event() gets one of the two bits,
 * ARM_SPI_Control(ARM_SPI_ABORT_TRANSFER) is called or the round ends. The
 * documentation of ARM_SPI_Send says: "During the operation it is not allowed
 * to call this function or any other data transfer function again." In the
 * callback and with interrupts masked the calls are made as elsewhere: the
 * documentation says nothing against them there.
 */
#include <stdbool.h>
#include <stdint.h>

#include "Driver_SPI.h"

#include "adapter.h"

static const char name_complete[] = "ARM_SPI_EVENT_TRANSFER_COMPLETE";
static const char name_mode_fault[] = "ARM_SPI_EVENT_MODE_FAULT";

extern ARM_DRIVER_SPI Driver_SPI2;

/* A send that the driver has accepted is open. */
static volatile bool sending;

static void spi_event(uint32_t event)
{
	bool complete = event & ARM_SPI_EVENT_TRANSFER_COMPLETE;
	bool fault = event & ARM_SPI_EVENT_MODE_FAULT;

	if (!complete && !fault) {
		return;
	}
	sending = false;
	if (complete && fault) {
		core_also(name_complete, 0, -1);
	}
	core_note(fault ? name_mode_fault : name_complete, 0, -1);
}

static int32_t spi_send(uint8_t *data, uint32_t size)
{
	int32_t status;

	if (sending) {
		return ADAPTER_NOT_MADE;
	}
	sending = true;
	status = Driver_SPI2.Send(data, size);
	if (status < ARM_DRIVER_OK) {
		sending = false;
	}
	return status;
}

static int32_t spi_abort(uint8_t *data, uint32_t size)
{
	(void)data;
	(void)size;
	sending = false;
	return Driver_SPI2.Control(ARM_SPI_ABORT_TRANSFER, 0);
}

static int32_t spi_busy(uint8_t *data, uint32_t size)
{
	(void)data;
	(void)size;
	return Driver_SPI2.GetStatus().busy ? 1 : 0;
}

const adapter_call adapter_calls[] = {
	spi_send,
	spi_abort,
	spi_busy,
};

const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
	sending = false;
}

int adapter_init(void)
{
	if (Driver_SPI2.Initialize(spi_event) < ARM_DRIVER_OK ||
	    Driver_SPI2.PowerControl(ARM_POWER_FULL) < ARM_DRIVER_OK) {
		return -1;
	}
	return 0;
}

/* ARM_SPI_MODE_MASTER takes the bus speed in bps as its argument. */
int adapter_speed(uint32_t hz)
{
	int32_t status = Driver_SPI2.Control(ARM_SPI_MODE_MASTER | ARM_SPI_CPOL0_CPHA0 |
					     ARM_SPI_DATA_BITS(8) | ARM_SPI_MSB_LSB |
					     ARM_SPI_SS_MASTER_UNUSED, hz);

	return status < ARM_DRIVER_OK ? -1 : 0;
}
