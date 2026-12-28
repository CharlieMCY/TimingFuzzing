/* Adapter of the RT-Thread timer device "timer2", a CLOCK_TIMER device of
 * clock_time on TIM2.
 *
 * rt_device_write is rt_device_write(timer, 0, &timeout, sizeof(timeout)),
 * with an rt_clock_timerval_t of sec 0 and of usec the value of the data: the
 * time of the request in periods of the counter, which counts at 1 MHz. The
 * actually written size, sizeof(timeout), becomes 0; any other return value
 * is passed on as it is.
 *
 * rt_device_control(CLOCK_TIMER_CTRL_STOP) is rt_device_control(timer,
 * CLOCK_TIMER_CTRL_STOP, RT_NULL); its rt_err_t is passed on as it is.
 *
 * rx_ind is the timeout callback, set with rt_device_set_rx_indicate(). It
 * names no request and reports no data units: core_note() gets 0 and -1.
 *
 * rt_device_write is not made while the time of a request runs, from a start
 * that the driver has accepted until rx_ind or until a stop that the driver
 * has accepted. The hardware of the bench says: "A start is not made while
 * the time of a request runs: the documentation does not say what a start
 * does then." Otherwise both calls are made in every place: the documentation
 * says of neither that it can block, and of the callback: "The callback runs
 * in the timer interrupt context, so it must be fast and non-blocking."
 */
#include <rtthread.h>
#include <rtdevice.h>
#include <board.h>

#include "adapter.h"

static const char note_rx_ind[] = "rx_ind";

#define TIMER_NAME	"timer2"
#define TIMER_HZ	1000000u	/* count rate of TIM2 */
#define US_PER_PERIOD	(1000000u / TIMER_HZ)
#define CHIP_HZ		80000000u	/* clock of TIM4 */
#define WAVE_HZ		1000000u	/* count rate of TIM4 */
#define WAVE_PERIOD	4u		/* period of TIM4, in counts */

static rt_device_t timer;
static rt_clock_timerval_t timeout;	/* handed over by the last start */
static volatile int time_runs;
static TIM_HandleTypeDef wave;		/* TIM4 */

static rt_err_t on_timeout(rt_device_t dev, rt_size_t size)
{
	(void)dev;
	(void)size;
	time_runs = 0;
	core_note(note_rx_ind, 0, -1);
	return RT_EOK;
}

static int32_t call_write(uint8_t *data, uint32_t size)
{
	rt_ssize_t ret;

	(void)size;
	if (time_runs)
		return ADAPTER_NOT_MADE;
	timeout.sec = 0;
	timeout.usec = data[0] * US_PER_PERIOD;
	time_runs = 1;
	ret = rt_device_write(timer, 0, &timeout, sizeof(timeout));
	if (ret != (rt_ssize_t)sizeof(timeout)) {
		time_runs = 0;
		return ret;
	}
	return 0;
}

static int32_t call_stop(uint8_t *data, uint32_t size)
{
	rt_err_t ret;

	(void)data;
	(void)size;
	ret = rt_device_control(timer, CLOCK_TIMER_CTRL_STOP, RT_NULL);
	if (ret == RT_EOK)
		time_runs = 0;
	return ret;
}

const adapter_call adapter_calls[] = {
	call_write,
	call_stop,
};

const unsigned adapter_call_count =
	sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
	time_runs = 0;
}

int adapter_init(void)
{
	rt_uint32_t freq = TIMER_HZ;
	rt_clock_timer_mode_t mode = CLOCK_TIMER_MODE_ONESHOT;
	TIM_SlaveConfigTypeDef gate = {
		.SlaveMode = TIM_SLAVEMODE_GATED,
		.InputTrigger = TIM_TS_ITR1,	/* trigger output of TIM2 */
	};
	TIM_OC_InitTypeDef channel = {
		.OCMode = TIM_OCMODE_PWM2,
		.Pulse = WAVE_PERIOD / 2,
		.OCPolarity = TIM_OCPOLARITY_HIGH,
		.OCFastMode = TIM_OCFAST_DISABLE,
	};
	GPIO_InitTypeDef pin = {
		.Pin = GPIO_PIN_9,
		.Mode = GPIO_MODE_AF_PP,
		.Pull = GPIO_PULLDOWN,
		.Speed = GPIO_SPEED_FREQ_VERY_HIGH,
		.Alternate = GPIO_AF2_TIM4,
	};
	rt_err_t ret;

	timer = rt_device_find(TIMER_NAME);
	if (!timer)
		return -1;
	ret = rt_device_open(timer, RT_DEVICE_OFLAG_RDWR);
	if (ret != RT_EOK)
		return -1;
	ret = rt_device_set_rx_indicate(timer, on_timeout);
	if (ret != RT_EOK)
		return -1;
	ret = rt_device_control(timer, CLOCK_TIMER_CTRL_FREQ_SET, &freq);
	if (ret != RT_EOK)
		return -1;
	ret = rt_device_control(timer, CLOCK_TIMER_CTRL_MODE_SET, &mode);
	if (ret != RT_EOK)
		return -1;

	/* TIM2 gives "counter enabled" as its trigger output. */
	MODIFY_REG(TIM2->CR2, TIM_CR2_MMS, TIM_TRGO_ENABLE);

	/* TIM4 on PB9: 1 MHz, period 4, high for half of it, gated by TIM2. */
	__HAL_RCC_TIM4_CLK_ENABLE();
	wave.Instance = TIM4;
	wave.Init.Prescaler = CHIP_HZ / WAVE_HZ - 1;
	wave.Init.CounterMode = TIM_COUNTERMODE_UP;
	wave.Init.Period = WAVE_PERIOD - 1;
	wave.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
	wave.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
	if (HAL_TIM_PWM_Init(&wave) != HAL_OK)
		return -1;
	if (HAL_TIM_SlaveConfigSynchro(&wave, &gate) != HAL_OK)
		return -1;
	if (HAL_TIM_PWM_ConfigChannel(&wave, &channel, TIM_CHANNEL_4) != HAL_OK)
		return -1;
	__HAL_RCC_GPIOB_CLK_ENABLE();
	HAL_GPIO_Init(GPIOB, &pin);
	if (HAL_TIM_PWM_Start(&wave, TIM_CHANNEL_4) != HAL_OK)
		return -1;
	return 0;
}

int adapter_speed(uint32_t hz)
{
	return hz == TIMER_HZ ? 0 : -1;
}
