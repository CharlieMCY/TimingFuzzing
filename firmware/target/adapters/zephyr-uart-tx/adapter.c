/* Adapter of the asynchronous transmission of Zephyr's UART driver on USART3.
 *
 * Calls:
 *   uart_tx        uart_tx() with the buffer and the size that it gets; the
 *                  time limit is switched off by SYS_FOREVER_US. It returns a
 *                  status code, which is the number.
 *   uart_tx_abort  uart_tx_abort(). It returns a status code, which is the
 *                  number.
 *
 * Notifications, events of the handler set by uart_callback_set(), each passed
 * on with the buffer evt->data.tx.buf and the number evt->data.tx.len:
 *   UART_TX_DONE     the event UART_TX_DONE.
 *   UART_TX_ABORTED  the event UART_TX_ABORTED.
 *
 * Every call is made in every place: the documentation forbids neither call in
 * a callback or with interrupts masked, and says of neither that it can block.
 */
#include <zephyr/device.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

#include "adapter.h"

static const char NOTE_TX_DONE[] = "UART_TX_DONE";
static const char NOTE_TX_ABORTED[] = "UART_TX_ABORTED";

static const struct device *const uart = DEVICE_DT_GET(DT_NODELABEL(usart3));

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

static int32_t call_tx(uint8_t *data, uint32_t size)
{
	return uart_tx(uart, data, size, SYS_FOREVER_US);
}

static int32_t call_tx_abort(uint8_t *data, uint32_t size)
{
	return uart_tx_abort(uart);
}

const adapter_call adapter_calls[] = {
	call_tx,
	call_tx_abort,
};

const unsigned int adapter_call_count = ARRAY_SIZE(adapter_calls);

void adapter_round(void)
{
}

int adapter_init(void)
{
	if (!device_is_ready(uart))
		return -1;
	if (uart_callback_set(uart, on_event, NULL) != 0)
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

	return uart_configure(uart, &cfg) == 0 ? 0 : -1;
}
