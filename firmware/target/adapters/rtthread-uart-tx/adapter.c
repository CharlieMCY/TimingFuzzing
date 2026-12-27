/* Adapter of the serial device "uart3" of RT-Thread (USART3), which it opens
 * with RT_DEVICE_FLAG_DMA_TX.
 *
 * rt_device_write: rt_device_write(serial, 0, data, size). A positive return,
 * the written size, becomes 0, and a negative one stays as it is. After a
 * return of 0 the number is the error code from rt_get_errno(): "0: It needs
 * to read the current thread's errno to determine the error status".
 *
 * tx_done: the callback that rt_device_set_tx_complete() sets; core_note()
 * gets the buffer that it passes and -1.
 *
 * No call is left out: the documentation forbids rt_device_write() at no
 * moment and in no place.
 */
#include <rtthread.h>
#include <rtdevice.h>

#include "adapter.h"

static const char note_tx_done[] = "tx_done";

static rt_device_t serial;
static struct serial_configure config = RT_SERIAL_CONFIG_DEFAULT;

static rt_err_t on_tx_done(rt_device_t dev, void *buffer)
{
	(void)dev;
	core_note(note_tx_done, buffer, -1);
	return RT_EOK;
}

static int32_t call_write(uint8_t *data, uint32_t size)
{
	rt_ssize_t written = rt_device_write(serial, 0, data, size);

	if (written > 0)
		return 0;
	if (written < 0)
		return written;
	return rt_get_errno();
}

const adapter_call adapter_calls[] = {
	call_write,
};
const unsigned adapter_call_count =
	sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
}

int adapter_init(void)
{
	serial = rt_device_find("uart3");
	if (!serial)
		return -1;
	if (rt_device_open(serial, RT_DEVICE_FLAG_DMA_TX) != RT_EOK)
		return -1;
	if (rt_device_set_tx_complete(serial, on_tx_done) != RT_EOK)
		return -1;
	config.data_bits = DATA_BITS_8;
	config.parity = PARITY_NONE;
	config.stop_bits = STOP_BITS_1;
	config.flowcontrol = RT_SERIAL_FLOWCONTROL_NONE;
	if (rt_device_control(serial, RT_DEVICE_CTRL_CONFIG, &config) != RT_EOK)
		return -1;
	return 0;
}

int adapter_speed(uint32_t hz)
{
	config.baud_rate = hz;
	if (rt_device_control(serial, RT_DEVICE_CTRL_CONFIG, &config) != RT_EOK)
		return -1;
	return 0;
}
