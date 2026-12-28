# The CAN driver of the STM32 with the CAN module of RIOT, which holds the
# calculation of the bit timing, and the pins of RIOT for the pull-up of PB8.
FEATURES_REQUIRED += periph_can periph_gpio
USEMODULE += can
