# The CAN driver, GPIO for the pull of PB8, and can_device_calc_bittiming() of
# the CAN stack, without the start-up of the stack.
FEATURES_REQUIRED += periph_can periph_gpio
USEMODULE += can
DISABLE_MODULE += auto_init_can
