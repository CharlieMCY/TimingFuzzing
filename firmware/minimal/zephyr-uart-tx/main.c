/* uart_tx() shortly after uart_tx_abort(), on an STM32 UART with a TX DMA channel.
 *
 * Each run sends buffer a, aborts it after three characters, and calls uart_tx() for
 * buffer b after a delay, while the characters of a that are still in the USART go out.
 * Two more buffers follow later. Right is: UART_TX_ABORTED for a, then one
 * UART_TX_DONE with the full length for each of b, c and d, and no call that fails.
 */
#include <errno.h>

#include <zephyr/device.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

static void put(const char *text)
{
	printk("%s", text);
}

#include "sweep.h"

#define CHARACTER (10u * 80000000u / 115200u) /* CPU cycles of one character */

static const struct device *const uart = DEVICE_DT_GET(DT_NODELABEL(dut));
static const uint8_t a[9] = "aaaaaaaaa", b[2] = "bb", c[1] = "c", d[1] = "d";

static void on_event(const struct device *dev, struct uart_event *evt, void *user_data)
{
	const uint8_t *buf = evt->data.tx.buf;
	size_t len = evt->data.tx.len;

	if (evt->type == UART_TX_ABORTED) {
		note(buf == a ? "UART_TX_ABORTED for a" : "UART_TX_ABORTED for another buffer");
	} else if (evt->type == UART_TX_DONE) {
		note(buf == a ? "UART_TX_DONE for a" :
		     buf == b ? (len == sizeof(b) ? "UART_TX_DONE for b" :
				 len == 0 ? "UART_TX_DONE for b with len 0" : "UART_TX_DONE for b with a wrong len") :
		     buf == c ? (len == sizeof(c) ? "UART_TX_DONE for c" : "UART_TX_DONE for c with a wrong len") :
				(len == sizeof(d) ? "UART_TX_DONE for d" : "UART_TX_DONE for d with a wrong len"));
	}
}

static void later(const uint8_t *buf, const char *einval, const char *ebusy, const char *other)
{
	int rc = uart_tx(uart, buf, 1, SYS_FOREVER_US);

	if (rc != 0) {
		note(rc == -EINVAL ? einval : rc == -EBUSY ? ebusy : other);
	}
	k_msleep(2);
}

int main(void)
{
	uart_callback_set(uart, on_event, NULL);
	sweep_init();
	put("uart_tx(a), uart_tx_abort() after three characters, then uart_tx(b) after a delay "
	    "in CPU cycles (80 MHz, 115200 baud)\n");
	for (uint32_t delay = 0; delay <= 2u * CHARACTER; delay += 8) {
		run_begin();
		uart_tx(uart, a, sizeof(a), SYS_FOREVER_US);
		wait_cycles(cycles(), 3u * CHARACTER);
		uart_tx_abort(uart);
		wait_cycles(cycles(), delay);
		if (uart_tx(uart, b, sizeof(b), SYS_FOREVER_US) != 0) {
			note("uart_tx(b) fails");
		}
		k_msleep(2);
		later(c, "uart_tx(c) returns -EINVAL", "uart_tx(c) returns -EBUSY", "uart_tx(c) fails");
		later(d, "uart_tx(d) returns -EINVAL", "uart_tx(d) returns -EBUSY", "uart_tx(d) fails");
		run_end(delay);
		uart_tx_abort(uart); /* brings a driver that is stuck back for the next run */
		k_msleep(2);
	}
	sweep_done();
	return 0;
}
