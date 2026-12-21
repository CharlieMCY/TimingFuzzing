# The bench core and one adapter as an application of RIOT. build.sh sets
# RIOTBASE, LAB_TARGET (firmware/target), LAB_ADAPTER and LAB_VERSION.
APPLICATION = bench
BOARD = pandora-stm32l496

EXTERNAL_BOARD_DIRS = $(CURDIR)/../boards
EXTERNAL_MODULE_DIRS = $(CURDIR)/../modules

# main() of the bench core is the main thread of RIOT. It runs for ever, so
# nothing else runs but interrupts. There is no console.
USEMODULE += lab_bench
USEMODULE += stdio_null

# A callback can make further calls of the driver, and so can the main thread.
CFLAGS += -DISR_STACKSIZE=2048 -DTHREAD_STACKSIZE_MAIN=4096

# The modules of RIOT that the adapter needs.
include $(LAB_TARGET)/adapters/$(LAB_ADAPTER)/modules.mk

include $(RIOTBASE)/Makefile.include
