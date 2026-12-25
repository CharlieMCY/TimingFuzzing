# The core and one adapter as an application of NuttX, in the directory
# external of its applications. build.sh sets LAB_TARGET (firmware/target),
# LAB_WS ($WS), LAB_ADAPTER (the folder of the adapter) and LAB_BUILD (the name
# of the build).
include $(APPDIR)/Make.defs

PROGNAME  = bench
PRIORITY  = SCHED_PRIORITY_DEFAULT
STACKSIZE = $(CONFIG_INIT_STACKSIZE)
MODULE    = $(CONFIG_LAB_BENCH)

# NuttX renames main() of MAINSRC to bench_main().
MAINSRC = main.c
CSRCS   = core.c control.c proto.c adapter.c

LAB_SRCDIRS = $(LAB_TARGET)/core $(LAB_TARGET)/../common $(LAB_ADAPTER)
LAB_INCDIRS = $(LAB_TARGET)/core $(LAB_TARGET)/../common $(LAB_WS)/st/cmsis-device-l4/Include \
              $(LAB_WS)/modules/hal/cmsis/CMSIS/Core/Include

VPATH   += $(foreach dir,$(LAB_SRCDIRS),:$(dir))
DEPPATH += $(foreach dir,$(LAB_SRCDIRS),--dep-path $(dir))
CFLAGS  += $(foreach dir,$(LAB_INCDIRS),${INCDIR_PREFIX}$(dir))
CFLAGS  += ${DEFINE_PREFIX}STM32L496xx ${DEFINE_PREFIX}LAB_BUILD=\"$(LAB_BUILD)\"

include $(APPDIR)/Application.mk
