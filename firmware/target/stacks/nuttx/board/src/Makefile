# Board code of the Alientek Pandora for the bench, built by NuttX as the library
# of its board: stm32_boot.c, and board.c of the adapter (build.sh sets
# LAB_TARGET and LAB_ADAPTER).
include $(TOPDIR)/Make.defs

CSRCS = stm32_boot.c board.c

VPATH   += :$(LAB_TARGET)/adapters/$(LAB_ADAPTER)
DEPPATH += --dep-path $(LAB_TARGET)/adapters/$(LAB_ADAPTER)

include $(TOPDIR)/boards/Board.mk
