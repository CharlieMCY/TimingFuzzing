# Board code of the Alientek Pandora, built by NuttX as the library of its board:
# stm32_boot.c, and board.c of the adapter or of the program (build.sh names its
# folder in LAB_BOARD).
include $(TOPDIR)/Make.defs

CSRCS = stm32_boot.c board.c

VPATH   += :$(LAB_BOARD)
DEPPATH += --dep-path $(LAB_BOARD)

include $(TOPDIR)/boards/Board.mk
