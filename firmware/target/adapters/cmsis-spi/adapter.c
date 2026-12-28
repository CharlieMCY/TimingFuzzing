/* Adapter of the SPI driver of the pack CMSIS-Driver_STM32 for SPI2, through
 * its access struct Driver_SPI2.
 *
 * The calls of the contract:
 * - ARM_SPI_Send is Driver_SPI2.Send(data, size). The number is the status
 *   code that it returns.
 * - ARM_SPI_Control(ARM_SPI_ABORT_TRANSFER) is
 *   Driver_SPI2.Control(ARM_SPI_ABORT_TRANSFER, 0). The number is the status
 *   code that it returns.
 * - ARM_SPI_GetStatus: busy is Driver_SPI2.GetStatus(). The number is 1 if
 *   the field busy of the ARM_SPI_STATUS that it returns is set, 0 if not.
 *
 * The notifications: the driver calls spi_event(), which
 * Driver_SPI2.Initialize registers, with a mask of events.
 * ARM_SPI_EVENT_TRANSFER_COMPLETE stands for the bit
 * ARM_SPI_EVENT_TRANSFER_COMPLETE of the mask, ARM_SPI_EVENT_MODE_FAULT for
 * the bit ARM_SPI_EVENT_MODE_FAULT; other bits are not passed on. The mask
 * names no request and no number of items. When both bits are set,
 * ARM_SPI_EVENT_TRANSFER_COMPLETE goes to core_also().
 *
 * The calls that are not made: ARM_SPI_Send while the adapter holds a send as
 * open, from a call of ARM_SPI_Send that returns ARM_DRIVER_OK until the
 * callback passes one of the two bits or a call of
 * ARM_SPI_Control(ARM_SPI_ABORT_TRANSFER) returns ARM_DRIVER_OK. The
 * documentation of ARM_SPI_Send: "During the operation it is not allowed to
 * call this function or any other data transfer function again." Every other
 * call is made in every place: the documentation forbids none of them and
 * says of none that it can block.
 */
#include <stdbool.h>
#include <stddef.h>

#include "Driver_SPI.h"
#include "adapter.h"

extern ARM_DRIVER_SPI Driver_SPI2;

static const char transfer_complete[] = "ARM_SPI_EVENT_TRANSFER_COMPLETE";
static const char mode_fault[] = "ARM_SPI_EVENT_MODE_FAULT";

/* Whether a send is open; written before the driver is called. */
static volatile bool sending;

static void spi_event(uint32_t event)
{
	bool complete = event & ARM_SPI_EVENT_TRANSFER_COMPLETE;
	bool fault = event & ARM_SPI_EVENT_MODE_FAULT;

	if (!complete && !fault)
		return;
	sending = false;
	if (complete && fault)
		core_also(transfer_complete, NULL, -1);
	core_note(fault ? mode_fault : transfer_complete, NULL, -1);
}

static int32_t spi_send(uint8_t *data, uint32_t size)
{
	int32_t ret;

	if (sending)
		return ADAPTER_NOT_MADE;
	sending = true;
	ret = Driver_SPI2.Send(data, size);
	if (ret != ARM_DRIVER_OK)
		sending = false;
	return ret;
}

static int32_t spi_abort(uint8_t *data, uint32_t size)
{
	bool was_sending = sending;
	int32_t ret;

	(void)data;
	(void)size;
	sending = false;
	ret = Driver_SPI2.Control(ARM_SPI_ABORT_TRANSFER, 0);
	if (ret != ARM_DRIVER_OK)
		sending = was_sending;
	return ret;
}

static int32_t spi_busy(uint8_t *data, uint32_t size)
{
	(void)data;
	(void)size;
	return Driver_SPI2.GetStatus().busy ? 1 : 0;
}

const adapter_call adapter_calls[] = { spi_send, spi_abort, spi_busy };
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
	sending = false;
}

int adapter_init(void)
{
	if (Driver_SPI2.Initialize(spi_event) != ARM_DRIVER_OK ||
	    Driver_SPI2.PowerControl(ARM_POWER_FULL) != ARM_DRIVER_OK)
		return -1;
	return 0;
}

/* The bus speed is the argument of ARM_SPI_MODE_MASTER: the mode is set with it. */
int adapter_speed(uint32_t hz)
{
	if (Driver_SPI2.Control(ARM_SPI_MODE_MASTER | ARM_SPI_CPOL0_CPHA0 | ARM_SPI_DATA_BITS(8) |
				ARM_SPI_MSB_LSB | ARM_SPI_SS_MASTER_UNUSED, hz) != ARM_DRIVER_OK)
		return -1;
	return 0;
}
