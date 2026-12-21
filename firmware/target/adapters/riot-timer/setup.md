# Set-up: riot-timer

| | |
|---|---|
| Calls | 0 `timer_set` with 4 ticks for each data unit, 1 `timer_clear` |
| Letters | C the callback of `timer_init` for this channel, O the callback for another channel |
| Device | `TIMER_DEV(0)`: TIM2, which counts at 1 MHz; the channel with the number 2. Headers `periph/gpio.h`, `periph/timer.h` |
| Not made | Call 0 while a time runs: the documentation does not say what happens to it. A time runs from a start that the driver has accepted until its notification, or until a stop that the driver has accepted. |
| Clock rate | Fixed: `adapter_speed` only compares `hz` with 1000000 |

PB10 is the output of this channel: high while the counter is below the value to which the driver has set the channel. The driver never touches the pin or this output. `adapter_init` contains this code after `timer_init`:

```c
	const gpio_t pin = GPIO_PIN(PORT_B, 10);

	TIM2->CCMR2 = TIM_CCMR2_OC3M_2 | TIM_CCMR2_OC3M_1; /* PWM mode 1: high below the compare value */
	TIM2->CCER = TIM_CCER_CC3E;
	gpio_init(pin, GPIO_OUT);
	gpio_clear(pin);
	gpio_init_af(pin, GPIO_AF1);
```

A cleared time leaves the value of the channel, and the pin stays high until it has passed. So that every request has an edge of its own, call 0 takes the pin from the timer while `timer_set` runs and holds it low:

```c
	const uint32_t mode = GPIOB->MODER; /* already low, if this call comes while another one runs */

	GPIOB->MODER = (mode & ~GPIO_MODER_MODE10) | GPIO_MODER_MODE10_0;
	/* timer_set */
	GPIOB->MODER = mode;
```
