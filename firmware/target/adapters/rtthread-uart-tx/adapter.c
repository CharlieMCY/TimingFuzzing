/*
 * Adapter of the serial driver of RT-Thread (serial V1) for the device "uart3",
 * USART3, opened in DMA transmit mode.
 *
 * Call 0 is rt_device_write(uart3, 0, data, size), with the buffer of the bench
 * itself and pos 0 ("this parameter is not used in uart device"). It returns
 * the written size, which becomes 0, or 0, which becomes the error status that
 * rt_get_errno() then gives ("It needs to read the current thread's errno to
 * determine the error status"); a negative number stays as it is.
 *
 * tx_done is the callback that rt_device_set_tx_complete() sets. It goes to
 * core_note() with the buffer that the callback passes, and -1.
 *
 * rt_device_write is not made with interrupts masked or in the callback, which
 * runs in an interrupt: "The calls of the driver are made in the main program
 * with interrupts enabled, and nowhere else: with interrupts masked or in a
 * callback a call does not return" (hardware of the bench).
 *
 * adapter_init() opens uart3 with RT_DEVICE_FLAG_DMA_TX and sets the callback.
 * adapter_speed() sets the baud rate, 8 data bits, no parity, 1 stop bit and no
 * flow control with RT_DEVICE_CTRL_CONFIG.
 */
#include <rtthread.h>
#include <rtdevice.h>
#include <stm32l4xx.h>

#include "adapter.h"

static const char name_tx_done[] = "tx_done";

static rt_device_t serial;

static rt_err_t tx_done(rt_device_t dev, void *buffer)
{
	(void)dev;
	core_note(name_tx_done, buffer, -1);
	return RT_EOK;
}

static int32_t call_write(uint8_t *data, uint32_t size)
{
	rt_ssize_t ret;

	if (__get_PRIMASK() || __get_IPSR())
		return ADAPTER_NOT_MADE;
	ret = rt_device_write(serial, 0, data, size);
	if (ret > 0)
		return 0;
	if (ret == 0)
		ret = rt_get_errno();
	return ret;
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
	if (rt_device_set_tx_complete(serial, tx_done) != RT_EOK)
		return -1;
	return 0;
}

int adapter_speed(uint32_t hz)
{
	struct serial_configure config = RT_SERIAL_CONFIG_DEFAULT;

	config.baud_rate = hz;
	config.data_bits = DATA_BITS_8;
	config.stop_bits = STOP_BITS_1;
	config.parity = PARITY_NONE;
	config.flowcontrol = RT_SERIAL_FLOWCONTROL_NONE;
	if (rt_device_control(serial, RT_DEVICE_CTRL_CONFIG, &config) != RT_EOK)
		return -1;
	return 0;
}
