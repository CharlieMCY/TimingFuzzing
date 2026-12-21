/* UART of RT-Thread, sending by DMA: 0 rt_device_write. Device "uart3", which is USART3
 * with TX on PB10, opened with RT_DEVICE_FLAG_DMA_TX. C is the callback of
 * rt_device_set_tx_complete; it names the request by its buffer and tells no amount.
 * O is the callback of rt_device_set_rx_indicate; it names no request and tells a size.
 *
 * The call returns what device_write() of the shared header makes of the return value
 * of the driver: 0 if the device has taken all units, the number of units if it has
 * taken a part of them, the errno if it has taken none, and UNEXPLAINED if the errno
 * then gives no reason.
 *
 * Not made: none. The documentation forbids rt_device_write at no moment and in no
 * place, and it names no other function for callbacks or for masked interrupts.
 */
#include <stddef.h>

#include "../../stacks/rtthread/rtthread.h"

static rt_device_t serial;
static struct serial_configure config = RT_SERIAL_CONFIG_DEFAULT;

static rt_err_t on_tx_complete(rt_device_t dev, void *buffer)
{
	bench_note('C', buffer, -1);
	return RT_EOK;
}

static rt_err_t on_rx_indicate(rt_device_t dev, rt_size_t size)
{
	bench_note('O', NULL, (int32_t)size);
	return RT_EOK;
}

static int32_t uart_write(uint8_t *data, uint32_t size)
{
	return device_write(serial, data, size);
}

const adapter_call adapter_calls[] = { uart_write };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

/* Opening the device initialises it: pins, clocks, DMA and interrupts come with the
 * device that RT-Thread has registered. The configuration can only be changed once the
 * device is open.
 */
int adapter_init(void)
{
	serial = rt_device_find("uart3");
	if (serial == RT_NULL) {
		return -1;
	}
	if (rt_device_open(serial, RT_DEVICE_FLAG_DMA_TX) != RT_EOK) {
		return -1;
	}
	if (rt_device_set_tx_complete(serial, on_tx_complete) != RT_EOK ||
	    rt_device_set_rx_indicate(serial, on_rx_indicate) != RT_EOK) {
		return -1;
	}
	return adapter_speed(config.baud_rate);
}

int adapter_speed(uint32_t hz)
{
	config.baud_rate = hz;
	return rt_device_control(serial, RT_DEVICE_CTRL_CONFIG, &config) == RT_EOK ? 0 : -1;
}
