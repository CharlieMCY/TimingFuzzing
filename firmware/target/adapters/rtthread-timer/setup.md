# Set-up: rtthread-timer

| | |
|---|---|
| Calls | 0 `rt_device_write` of the timeout, by `device_write()` of the shared header, 4 us for each data unit; 1 `rt_device_control` with `CLOCK_TIMER_CTRL_STOP` |
| Letters | C the callback of `rt_device_set_rx_indicate` |
| Device | Device "timer2": TIM2, in the mode `CLOCK_TIMER_MODE_ONESHOT` |
| Not made | Call 0 while a time runs: the documentation does not say what happens to it. A time runs from a start that the driver has accepted until its notification, or until a stop that the driver has accepted. |
| Clock rate | The counting rate, by `rt_device_control` with `CLOCK_TIMER_CTRL_FREQ_SET` |

PB9 changes every 2 us while TIM2 counts, and stands still otherwise: TIM2 tells TIM4 that it counts, and TIM4 counts only then. The driver never touches this. `adapter_init` contains this code after the device is open (`stm32l4xx_hal.h`):

```c
	GPIO_InitTypeDef pin = { .Pin = GPIO_PIN_9, .Mode = GPIO_MODE_AF_PP, .Pull = GPIO_NOPULL,
				 .Speed = GPIO_SPEED_FREQ_HIGH, .Alternate = GPIO_AF2_TIM4 };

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
```
