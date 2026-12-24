/* A hardware timer of the STM32 in oneshot mode, stopped at about the moment at which
 * it expires, and then started again (bsp/stm32/libraries/HAL_Drivers/drivers/drv_tim.c).
 *
 * Each run starts a timer of 50 us, stops it after a delay, and starts a timer of 2 ms.
 * Right is: the callback of the first timer comes after 50 us or not at all, and the
 * callback of the second timer comes after 2 ms. After the stop the program also looks
 * whether the update flag of the timer is set. The runs follow each other without a new
 * start of the device, so the output also shows what a run leaves behind.
 */
#include <rtthread.h>
#include <rtdevice.h>

static void put(const char *text)
{
	rt_kprintf("%s", text);
}

#include "sweep.h"

#define CYCLES_PER_MS 80000u
#define TIM2_SR       (*(volatile uint32_t *)0x40000010u) /* status register of TIM2 of an STM32L4 */
#define TIM2_SR_UIF   1u                                  /* its update flag */

static volatile int second;     /* the second timer has been started */
static volatile uint32_t began; /* when the timer that runs was started */

static rt_err_t on_timeout(rt_device_t device, rt_size_t size)
{
	(void)device;
	(void)size;
	uint32_t after = cycles() - began;

	if (!second) {
		note(after < CYCLES_PER_MS / 40u ? "first timer: timeout at once" : "first timer: timeout after 50 us");
	} else {
		note(after < CYCLES_PER_MS ? "second timer: timeout at once" : "second timer: timeout after 2 ms");
	}
	return RT_EOK;
}

int main(void)
{
	rt_device_t timer = rt_device_find("timer2");
	rt_clock_timer_mode_t mode = CLOCK_TIMER_MODE_ONESHOT;
	rt_uint32_t hz = 1000000;
	rt_clock_timerval_t first = { .sec = 0, .usec = 50 }, next = { .sec = 0, .usec = 2000 };

	rt_device_open(timer, RT_DEVICE_OFLAG_RDWR);
	rt_device_set_rx_indicate(timer, on_timeout);
	rt_device_control(timer, CLOCK_TIMER_CTRL_FREQ_SET, &hz);
	rt_device_control(timer, CLOCK_TIMER_CTRL_MODE_SET, &mode);
	sweep_init();
	put("A oneshot timer of 50 us, CLOCK_TIMER_CTRL_STOP after a delay in CPU cycles (80 MHz), "
	    "then a oneshot timer of 2 ms\n");
	for (uint32_t delay = 0; delay <= 8000; delay += 4) {
		run_begin();
		second = 0;
		began = cycles();
		rt_device_write(timer, 0, &first, sizeof(first));
		wait_cycles(cycles(), delay);
		rt_device_control(timer, CLOCK_TIMER_CTRL_STOP, RT_NULL);
		if (TIM2_SR & TIM2_SR_UIF) {
			note("after the stop the update flag is set");
		}
		began = cycles();
		second = 1;
		rt_device_write(timer, 0, &next, sizeof(next));
		rt_thread_mdelay(4);
		run_end(delay);
	}
	sweep_done();
	return 0;
}
