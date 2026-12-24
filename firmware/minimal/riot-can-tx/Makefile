# The minimal program of the CAN driver of the STM32 as an application of RIOT.
APPLICATION = minimal
BOARD ?= pandora-stm32l496
EXTERNAL_BOARD_DIRS ?= $(CURDIR)/../../target/stacks/riot/boards

FEATURES_REQUIRED += periph_can
USEMODULE += can

# The output goes to the UART of the board by the UART driver itself.
FEATURES_REQUIRED += periph_uart
USEMODULE += stdio_null
INCLUDES += -I$(CURDIR)/..

include $(RIOTBASE)/Makefile.include
