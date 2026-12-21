/* RT-Thread clock timer: 0 rt_device_write of the timeout, 4 us for each data unit,
 * 1 rt_device_control with CLOCK_TIMER_CTRL_STOP. Device "timer2": TIM2, in the mode
 * CLOCK_TIMER_MODE_ONESHOT. C is the callback of rt_device_set_rx_indicate; it names
 * neither the request nor an amount, its size is that of the timeout structure.
 *
 * Call 0 returns 0 if the device has taken the timeout structure, the number of bytes
 * if it has taken a part of it, and otherwise the errno, or UNEXPLAINED if the errno
 * gives no reason: see device_write(). Call 1 returns the return value of the driver.
 *
 * Not made: call 0 while a time runs, that is from a start that the driver has accepted
 * until its notification, or until a stop that the driver has accepted. The
 * documentation does not say what happens to such a call.
 */
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include <stm32l4xx_hal.h>

#include "../../stacks/rtthread/rtthread.h"

#define UNIT_US 4u /* time for one data unit */

static rt_device_t device;
static rt_clock_timerval_t timeouts[ADAPTER_REQUESTS]; /* what each request hands to the driver */
static volatile bool running; /* a time was started, and has neither ended nor been stopped */

static rt_err_t on_timeout(rt_device_t from, rt_size_t size)
{
	running = false;
	bench_note('C', NULL, -1);
	return RT_EOK;
}

static int32_t start(uint8_t *data, uint32_t size)
{
	rt_clock_timerval_t *timeout;
	int32_t rc;

	if (running) {
		return REFUSED;
	}
	timeout = &timeouts[bench_request(data)];
	timeout->sec = 0;
	timeout->usec = (rt_int32_t)(UNIT_US * size);
	running = true; /* before the call, because the callback can come while it is made */
	rc = device_write(device, timeout, sizeof(*timeout));
	if (rc != 0) {
		running = false;
	}
	return rc;
}

static int32_t stop(uint8_t *data, uint32_t size)
{
	rt_err_t rc = rt_device_control(device, CLOCK_TIMER_CTRL_STOP, RT_NULL);

	if (rc == RT_EOK) {
		running = false;
	}
	return rc;
}

const adapter_call adapter_calls[] = { start, stop };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

void adapter_round(void)
{
	running = false;
	memset(timeouts, 0, sizeof(timeouts));
}

int adapter_init(void)
{
	GPIO_InitTypeDef pin = { .Pin = GPIO_PIN_9, .Mode = GPIO_MODE_AF_PP, .Pull = GPIO_NOPULL,
				 .Speed = GPIO_SPEED_FREQ_HIGH, .Alternate = GPIO_AF2_TIM4 };
	rt_clock_timer_mode_t mode = CLOCK_TIMER_MODE_ONESHOT;

	device = rt_device_find("timer2");
	if (device == RT_NULL || rt_device_open(device, RT_DEVICE_OFLAG_RDWR) != RT_EOK ||
	    rt_device_set_rx_indicate(device, on_timeout) != RT_EOK ||
	    rt_device_control(device, CLOCK_TIMER_CTRL_MODE_SET, &mode) != RT_EOK) {
		return -1;
	}

	/* PB9 changes every 2 us while TIM2 counts, and stands still otherwise: TIM2 tells
	 * TIM4 that it counts, and TIM4 counts only then. The driver never touches this.
	 */
	TIM2->CR2 = (TIM2->CR2 & ~TIM_CR2_MMS) | TIM_CR2_MMS_0; /* trigger output: the counter is enabled */
	__HAL_RCC_TIM4_CLK_ENABLE();
	TIM4->PSC = SystemCoreClock / 1000000u - 1u;
	TIM4->ARR = 3;  /* 4 us */
	TIM4->CCR4 = 2; /* high for half of them */
	TIM4->CCMR2 = TIM_CCMR2_OC4M_2 | TIM_CCMR2_OC4M_1;
	TIM4->CCER = TIM_CCER_CC4E;
	TIM4->EGR = TIM_EGR_UG;
	TIM4->SMCR = TIM_SMCR_TS_0 | TIM_SMCR_SMS_2 | TIM_SMCR_SMS_0; /* counts while its input from TIM2 is high */
	TIM4->CR1 = TIM_CR1_CEN;
	__HAL_RCC_GPIOB_CLK_ENABLE();
	HAL_GPIO_Init(GPIOB, &pin);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	rt_uint32_t freq = hz;

	return rt_device_control(device, CLOCK_TIMER_CTRL_FREQ_SET, &freq) == RT_EOK ? 0 : -1;
}
