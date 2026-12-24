/* uartStopSend() while frames are still in the USART (STM32, USARTv2).
 *
 * Each run starts a transmission of eight frames and stops it after a delay. Right is,
 * by the documentation of uartStopSend(): "Stopping a transmission also suppresses the
 * transmission callbacks", so no callback after a stop that found a transmission.
 */
#include <string.h>

#include "hal.h"

static void put(const char *text)
{
	sdWrite(&SD1, (const uint8_t *)text, strlen(text));
}

#include "sweep.h"

static void txend1(UARTDriver *uartp)
{
	(void)uartp;
	note("txend1_cb");
}

static void txend2(UARTDriver *uartp)
{
	(void)uartp;
	note("txend2_cb");
}

int main(void)
{
	static const SerialConfig console = { .speed = 115200 };
	static const UARTConfig config = { .txend1_cb = txend1, .txend2_cb = txend2, .speed = 921600 };
	static const uint8_t data[8] = "abcdefgh";

	halInit();
	osalSysEnable();
	palSetPadMode(GPIOA, 9, PAL_MODE_ALTERNATE(7));  /* USART1 TX, the console */
	palSetPadMode(GPIOB, 10, PAL_MODE_ALTERNATE(7)); /* USART3 TX, the UART of the program */
	sdStart(&SD1, &console);
	uartStart(&UARTD3, &config);
	sweep_init();
	put("uartStartSend(8 frames, 921600 baud), then uartStopSend() after a delay in CPU cycles (80 MHz)\n");
	for (uint32_t delay = 0; delay <= 8000; delay += 16) {
		run_begin();
		uartStartSend(&UARTD3, sizeof(data), data);
		wait_cycles(cycles(), delay);
		if (uartStopSend(&UARTD3) == UART_ERR_NOT_ACTIVE) {
			note("the stop finds no transmission");
		}
		wait_cycles(cycles(), 80000); /* 1 ms: the frames in the USART have gone out */
		run_end(delay);
	}
	sweep_done();
	while (true) {
	}
}
