# Set-up: zephyr-counter

| | |
|---|---|
| Calls | 0 `counter_set_channel_alarm` with a relative time of 4 ticks for each data unit, 1 `counter_cancel_channel_alarm` |
| Letters | C the callback of the alarm |
| Device | `DEVICE_DT_GET(DT_NODELABEL(dut))`: TIM2, which counts at 1 MHz; the channel with the number 2. The adapter starts the counter once, in `adapter_init` |
| On the pin | PB10 is the output of this channel (`stm32_ll_bus.h`, `stm32_ll_gpio.h`, `stm32_ll_tim.h`): pin function `LL_GPIO_AF_1`, channel `LL_TIM_CHANNEL_CH3` in `LL_TIM_OCMODE_PWM1`, enabled. It is high while the counter is below the time of the alarm. The adapter sets this up before it starts the counter; the driver never touches it |
| Not made | A call while another call of the driver runs. "API is not thread safe." |
| Clock rate | Fixed: `adapter_speed` only compares `hz` with `counter_get_frequency` |
