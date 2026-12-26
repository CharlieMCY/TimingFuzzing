/*
 * Adapter of the asynchronous UART API of Zephyr (uart.h) on USART3.
 *
 * Calls:
 *	uart_tx		uart_tx(dev, data, size, SYS_FOREVER_US) with the buffer
 *			and the size of the call; "@ref SYS_FOREVER_US disables
 *			timeout."
 *	uart_tx_abort	uart_tx_abort(dev)
 * Both return a status code, 0 or a negative errno value, which is passed on
 * as it is.
 *
 * Notifications: events that the driver passes to the callback set with
 * uart_callback_set(). core_note() gets evt->data.tx.buf and
 * evt->data.tx.len.
 *	UART_TX_DONE	an event of type UART_TX_DONE
 *	UART_TX_ABORTED	an event of type UART_TX_ABORTED
 *
 * Every call is made in every place: uart.h forbids neither of them in a
 * callback or with interrupts masked.
 */
#include <zephyr/device.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/sys/clock.h>
#include <zephyr/sys/util.h>

#include "adapter.h"

static const char note_tx_done[] = "UART_TX_DONE";
static const char note_tx_aborted[] = "UART_TX_ABORTED";

static const struct device *const uart_dev =
	DEVICE_DT_GET(DT_NODELABEL(usart3));

static void uart_callback(const struct device *dev, struct uart_event *evt,
			  void *user_data)
{
	if (evt->type == UART_TX_DONE)
		core_note(note_tx_done, evt->data.tx.buf, evt->data.tx.len);
	else if (evt->type == UART_TX_ABORTED)
		core_note(note_tx_aborted, evt->data.tx.buf, evt->data.tx.len);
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

const unsigned int adapter_call_count = ARRAY_SIZE(adapter_calls);

void adapter_round(void)
{
}

int adapter_init(void)
{
	if (!device_is_ready(uart_dev))
		return -1;
	if (uart_callback_set(uart_dev, uart_callback, NULL))
		return -1;
	return 0;
}

int adapter_speed(uint32_t hz)
{
	const struct uart_config config = {
		.baudrate = hz,
		.parity = UART_CFG_PARITY_NONE,
		.stop_bits = UART_CFG_STOP_BITS_1,
		.data_bits = UART_CFG_DATA_BITS_8,
		.flow_ctrl = UART_CFG_FLOW_CTRL_NONE,
	};

	if (uart_configure(uart_dev, &config))
		return -1;
	return 0;
}
