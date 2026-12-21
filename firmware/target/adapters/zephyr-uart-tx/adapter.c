/* UART, transmission: 0 uart_tx without a timeout, 1 uart_tx_abort. Device
 * DT_NODELABEL(dut): USART3, TX on PB10, with DMA. D is UART_TX_DONE, X is
 * UART_TX_ABORTED, O is any other event; D and X name the request and its amount.
 * Each call returns the return value of the driver.
 *
 * Not made: none. The documentation forbids neither call at any moment or in any
 * place: it gives a return value for uart_tx during an ongoing transfer and for
 * uart_tx_abort without an active transmission, and it says nothing against a call
 * in the event handler or with interrupts masked.
 */
#include <stddef.h>

#include <zephyr/device.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>

#include "adapter.h"

static const struct device *const uart = DEVICE_DT_GET(DT_NODELABEL(dut));

static void on_event(const struct device *dev, struct uart_event *evt, void *user_data)
{
	switch (evt->type) {
	case UART_TX_DONE:
		bench_note('D', evt->data.tx.buf, evt->data.tx.len);
		break;
	case UART_TX_ABORTED:
		bench_note('X', evt->data.tx.buf, evt->data.tx.len);
		break;
	default:
		bench_note('O', NULL, -1);
		break;
	}
}

static int32_t tx(uint8_t *data, uint32_t size)
{
	return uart_tx(uart, data, size, SYS_FOREVER_US);
}

static int32_t tx_abort(uint8_t *data, uint32_t size)
{
	return uart_tx_abort(uart);
}

const adapter_call adapter_calls[] = { tx, tx_abort };
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

int adapter_init(void)
{
	if (!device_is_ready(uart)) {
		return -1;
	}
	return uart_callback_set(uart, on_event, NULL) == 0 ? 0 : -1;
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

	return uart_configure(uart, &config) == 0 ? 0 : -1;
}
