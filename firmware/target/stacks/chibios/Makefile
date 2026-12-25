# Target firmware with a driver of ChibiOS: its HAL without a kernel, as in its
# example demos/STM32/HAL-STM32F407-DISCOVERY, the core and one adapter.
# build.sh calls it with CHIBIOS, HERE, TARGET, ADAPTER, VERSION and BUILD, and
# with LAB_ADAPTER, the folder of the adapter, in the environment. With PROGRAM,
# the folder of a program with main() and its own cfg, it builds that program in place
# of the core and an adapter.
USE_OPT = -O2 -ggdb -fomit-frame-pointer -falign-functions=16
USE_COPT =
USE_CPPOPT = -fno-rtti
USE_LINK_GC = yes
USE_LDOPT =
USE_LTO = no
USE_VERBOSE_COMPILE = no
# The smart build reads halconf.h of CONFDIR itself, and that of a program only names
# what it adds: a program is built with all files of the HAL.
USE_SMART_BUILD = $(if $(PROGRAM),no,yes)
USE_PROCESS_STACKSIZE = 0x800
USE_EXCEPTIONS_STACKSIZE = 0x800
USE_FPU = no
USE_FPU_OPT = -mfloat-abi=$(USE_FPU) -mfpu=fpv4-sp-d16

PROJECT = image
MCU = cortex-m4
CONFDIR := $(if $(PROGRAM),$(PROGRAM)/cfg,$(HERE)/cfg)
BUILDDIR := $(BUILD)
DEPDIR := $(BUILD)/.dep

include $(CHIBIOS)/os/license/license.mk
include $(CHIBIOS)/os/common/startup/ARMCMx/compilers/GCC/mk/startup_stm32l4xx.mk
include $(CHIBIOS)/os/common/portability/GCC/ccportab.mk
include $(CHIBIOS)/os/hal/hal.mk
include $(CHIBIOS)/os/hal/ports/STM32/STM32L4xx/platform.mk
include $(HERE)/board/board.mk
include $(CHIBIOS)/os/hal/osal/os-less/ARMCMx/osal.mk
include $(CHIBIOS)/tools/mk/autobuild.mk

LDSCRIPT = $(STARTUPLD)/STM32L496xG.ld
ifdef PROGRAM
CSRC = $(ALLCSRC) $(PROGRAM)/main.c
INCDIR = $(CONFDIR) $(ALLINC) $(dir $(PROGRAM))
UDEFS = -DSTM32L496xx
else
CSRC = $(ALLCSRC) $(HERE)/glue.c $(TARGET)/core/core.c $(TARGET)/core/main.c $(TARGET)/core/control.c \
       $(TARGET)/../common/proto.c $(LAB_ADAPTER)/adapter.c
INCDIR = $(CONFDIR) $(ALLINC) $(TARGET)/core $(TARGET)/../common
UDEFS = -DSTM32L496xx -DLAB_BUILD=\"$(ADAPTER)-$(VERSION)\"
endif
CPPSRC = $(ALLCPPSRC)
ASMSRC = $(ALLASMSRC)
ASMXSRC = $(ALLXASMSRC)
CWARN = -Wall -Wextra -Wundef -Wstrict-prototypes
CPPWARN = -Wall -Wextra -Wundef
UADEFS =
UINCDIR =
ULIBDIR =
ULIBS =

RULESPATH = $(CHIBIOS)/os/common/startup/ARMCMx/compilers/GCC/mk
include $(RULESPATH)/arm-none-eabi.mk
include $(RULESPATH)/rules.mk
