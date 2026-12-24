# The minimal program of the oneshot timer as an application of NuttX. The build
# (firmware/target/stacks/nuttx/build.sh) copies this folder to the directory external
# of the applications and names the folder of sweep.h in LAB_PROGRAM.
include $(APPDIR)/Make.defs

PROGNAME  = minimal
PRIORITY  = SCHED_PRIORITY_DEFAULT
STACKSIZE = $(CONFIG_INIT_STACKSIZE)
MODULE    = $(CONFIG_LAB_MINIMAL)

MAINSRC = main.c
CFLAGS += ${INCDIR_PREFIX}$(LAB_PROGRAM)/..

include $(APPDIR)/Application.mk
