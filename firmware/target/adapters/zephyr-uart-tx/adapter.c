/* Zephyr asynchronous UART, transmit: 0 uart_tx, 1 uart_tx_abort. */
#include <zephyr/kernel.h>
#include <zephyr/drivers/uart.h>

#include "adapter.h"

static const struct device *const dut = DEVICE_DT_GET(DT_NODELABEL(dut));

static int32_t tx(uint8_t *data, uint32_t size)
{
	return uart_tx(dut, data, size, SYS_FOREVER_US);
}

static int32_t tx_abort(uint8_t *data, uint32_t size)
{
	return uart_tx_abort(dut);
}

const adapter_call adapter_calls[] = { tx, tx_abort };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

static void on_event(const struct device *dev, struct uart_event *e, void *user)
{
	if (e->type == UART_TX_DONE || e->type == UART_TX_ABORTED) {
		bench_note(e->type == UART_TX_DONE ? 'D' : 'X', e->data.tx.buf, e->data.tx.len);
	} else {
		bench_note('O', NULL, -1); /* any other event */
	}
}

int adapter_init(void)
{
	return uart_callback_set(dut, on_event, NULL);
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

	return uart_configure(dut, &config);
}
