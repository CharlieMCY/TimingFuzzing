/* Adapter of the clock_timer device of RT-Thread on TIM2, "timer2".
 *
 * rt_device_write: rt_device_write(timer2, 0, &tv, sizeof(tv)), with tv the
 * time of the request, data[0] periods of the counter at the counting
 * frequency of adapter_speed(), in seconds and microseconds to the nearest
 * microsecond. The written size, which tells success, becomes 0; a failure is
 * returned as it is, 0.
 *
 * rt_device_control(CLOCK_TIMER_CTRL_STOP): rt_device_control(timer2,
 * CLOCK_TIMER_CTRL_STOP, RT_NULL), whose status code is passed on as it is.
 *
 * rx_ind: the timeout callback set with rt_device_set_rx_indicate(). It passes
 * the device and the size of rt_clock_timerval_t: data 0, amount -1.
 *
 * Both calls are made everywhere: the documentation forbids neither in a
 * callback nor with interrupts masked.
 *
 * Set-up: timer2 is opened in read-write mode and set to one-shot mode, and
 * adapter_speed() sets its counting frequency (CLOCK_TIMER_CTRL_FREQ_SET).
 * TIM2 gives "counter enabled" as its trigger output; TIM4, gated by it,
 * counts at 1 MHz with a period of 4, and its channel 4 drives PB9 high for
 * half of it.
 */
#include <rtthread.h>
#include <rtdevice.h>
#include <board.h>

#include "adapter.h"

static const char rx_ind[] = "rx_ind";

static rt_device_t timer;
static uint32_t speed;		/* counting frequency of timer2, in Hz */
static TIM_HandleTypeDef tim4;

static rt_err_t timeout_cb(rt_device_t dev, rt_size_t size)
{
	(void)dev;
	(void)size;
	core_note(rx_ind, 0, -1);
	return RT_EOK;
}

static int32_t call_write(uint8_t *data, uint32_t size)
{
	uint32_t us = ((uint32_t)data[0] * 1000000u + speed / 2) / speed;
	rt_clock_timerval_t tv = {
		.sec = us / 1000000u,
		.usec = us % 1000000u,
	};
	rt_ssize_t n;

	(void)size;
	n = rt_device_write(timer, 0, &tv, sizeof(tv));
	return n > 0 ? 0 : (int32_t)n;
}

static int32_t call_stop(uint8_t *data, uint32_t size)
{
	(void)data;
	(void)size;
	return rt_device_control(timer, CLOCK_TIMER_CTRL_STOP, RT_NULL);
}

const adapter_call adapter_calls[] = {
	call_write,
	call_stop,
};

const unsigned adapter_call_count =
	sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
}

int adapter_init(void)
{
	rt_clock_timer_mode_t mode = CLOCK_TIMER_MODE_ONESHOT;
	TIM_SlaveConfigTypeDef gate = {
		.SlaveMode = TIM_SLAVEMODE_GATED,
		.InputTrigger = TIM_TS_ITR1,	/* TIM2 */
	};
	TIM_OC_InitTypeDef pwm = {
		.OCMode = TIM_OCMODE_PWM1,
		.Pulse = 2,
		.OCPolarity = TIM_OCPOLARITY_HIGH,
		.OCFastMode = TIM_OCFAST_DISABLE,
	};
	GPIO_InitTypeDef pin = {
		.Pin = GPIO_PIN_9,
		.Mode = GPIO_MODE_AF_PP,
		.Pull = GPIO_NOPULL,
		.Speed = GPIO_SPEED_FREQ_VERY_HIGH,
		.Alternate = GPIO_AF2_TIM4,
	};

	__HAL_RCC_TIM2_CLK_ENABLE();
	__HAL_RCC_TIM4_CLK_ENABLE();
	__HAL_RCC_GPIOB_CLK_ENABLE();

	timer = rt_device_find("timer2");
	if (!timer || rt_device_open(timer, RT_DEVICE_OFLAG_RDWR) ||
	    rt_device_set_rx_indicate(timer, timeout_cb) ||
	    rt_device_control(timer, CLOCK_TIMER_CTRL_MODE_SET, &mode))
		return -1;

	/* TIM2 gives "counter enabled" as its trigger output. */
	MODIFY_REG(TIM2->CR2, TIM_CR2_MMS, TIM_TRGO_ENABLE);

	tim4.Instance = TIM4;
	tim4.Init.Prescaler = HAL_RCC_GetPCLK1Freq() / 1000000 - 1;
	tim4.Init.CounterMode = TIM_COUNTERMODE_UP;
	tim4.Init.Period = 4 - 1;
	tim4.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
	tim4.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
	if (HAL_TIM_PWM_Init(&tim4) ||
	    HAL_TIM_SlaveConfigSynchro(&tim4, &gate) ||
	    HAL_TIM_PWM_ConfigChannel(&tim4, &pwm, TIM_CHANNEL_4) ||
	    HAL_TIM_PWM_Start(&tim4, TIM_CHANNEL_4))
		return -1;
	HAL_GPIO_Init(GPIOB, &pin);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	rt_uint32_t freq = hz;

	if (rt_device_control(timer, CLOCK_TIMER_CTRL_FREQ_SET, &freq))
		return -1;
	speed = hz;
	return 0;
}
