/*
 * Adapter of the asynchronous transmission of the UART API of Zephyr,
 * zephyr/drivers/uart.h, on USART3.
 *
 * Calls:
 *   uart_tx        uart_tx(dev, data, size, SYS_FOREVER_US) with the buffer
 *                  of the bench itself; SYS_FOREVER_US switches the timeout
 *                  off. The number is the status code that it returns.
 *   uart_tx_abort  uart_tx_abort(dev). The number is the status code that
 *                  it returns.
 *
 * Notifications, the events that the event handler set by
 * uart_callback_set() gets, each passed on with evt->data.tx.buf as the
 * buffer and evt->data.tx.len as the number of data units:
 *   UART_TX_DONE     the event UART_TX_DONE
 *   UART_TX_ABORTED  the event UART_TX_ABORTED
 * The other events are not passed on.
 *
 * Calls not made: none. The documentation forbids neither call in the
 * event handler or with interrupts masked.
 *
 * Set-up: app.overlay and prj.conf; adapter_init() sets the event handler,
 * adapter_speed() the baud rate by uart_configure().
 */

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

#include "adapter.h"

static const char NOTE_TX_DONE[] = "UART_TX_DONE";
static const char NOTE_TX_ABORTED[] = "UART_TX_ABORTED";

static const struct device *const uart_dev =
	DEVICE_DT_GET(DT_NODELABEL(usart3));

static void on_event(const struct device *dev, struct uart_event *evt,
		     void *user_data)
{
	switch (evt->type) {
	case UART_TX_DONE:
		core_note(NOTE_TX_DONE, evt->data.tx.buf,
			  (int32_t)evt->data.tx.len);
		break;
	case UART_TX_ABORTED:
		core_note(NOTE_TX_ABORTED, evt->data.tx.buf,
			  (int32_t)evt->data.tx.len);
		break;
	default:
		break;
	}
}

static int32_t call_uart_tx(uint8_t *data, uint32_t size)
{
	return uart_tx(uart_dev, data, size, SYS_FOREVER_US);
}

static int32_t call_uart_tx_abort(uint8_t *data, uint32_t size)
{
	return uart_tx_abort(uart_dev);
}

const adapter_call adapter_calls[] = {
	call_uart_tx,
	call_uart_tx_abort,
};

const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

void adapter_round(void)
{
}

int adapter_init(void)
{
	if (!device_is_ready(uart_dev))
		return -1;
	if (uart_callback_set(uart_dev, on_event, NULL))
		return -1;
	return 0;
}

int adapter_speed(uint32_t hz)
{
	const struct uart_config cfg = {
		.baudrate = hz,
		.parity = UART_CFG_PARITY_NONE,
		.stop_bits = UART_CFG_STOP_BITS_1,
		.data_bits = UART_CFG_DATA_BITS_8,
		.flow_ctrl = UART_CFG_FLOW_CTRL_NONE,
	};

	if (uart_configure(uart_dev, &cfg))
		return -1;
	return 0;
}
