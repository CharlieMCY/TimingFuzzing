# The core, compiled as it is, and the adapter (../../app/Makefile).
SRC = core.c main.c control.c proto.c adapter.c

VPATH = $(LAB_TARGET)/core:$(LAB_TARGET)/../common:$(LAB_ADAPTER)

INCLUDES += -I$(LAB_TARGET)/core -I$(LAB_TARGET)/../common
CFLAGS += -O2 -DLAB_BUILD=\"$(LAB_BUILD)\"

include $(RIOTBASE)/Makefile.base
