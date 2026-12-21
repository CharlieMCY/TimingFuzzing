# What the adapter needs of RIOT: the CAN driver of the STM32, and the CAN module
# with the computation of the bit timing, which the driver calls.
FEATURES_REQUIRED += periph_can
USEMODULE += can
