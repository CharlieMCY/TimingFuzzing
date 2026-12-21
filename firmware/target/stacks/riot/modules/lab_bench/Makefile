# The bench core, compiled as it is, and the adapter (../../app/Makefile).
SRC = bench.c control.c proto.c adapter.c system_stm32l4xx.c

# ST's file reads the clock rate from the registers of the chip
# (SystemCoreClockUpdate). It comes with the headers of the chip.
VPATH = $(LAB_TARGET)/core:$(LAB_TARGET)/../common:$(LAB_TARGET)/adapters/$(LAB_ADAPTER):$(BUILD_DIR)/pkg/stm32cmsis/l4/Source/Templates

INCLUDES += -I$(LAB_TARGET)/core -I$(LAB_TARGET)/../common
CFLAGS += -O2 -DLAB_BUILD=\"$(LAB_ADAPTER)-$(LAB_VERSION)\" -include $(CURDIR)/clock.h

include $(RIOTBASE)/Makefile.base
