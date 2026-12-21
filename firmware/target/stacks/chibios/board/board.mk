# The board code of ChibiOS for an STM32L496, with the pins of this bench (board.h).
BOARDSRC = $(CHIBIOS)/os/hal/boards/ST_NUCLEO144_L496ZG/board.c
BOARDINC = $(HERE)/board
ALLCSRC += $(BOARDSRC)
ALLINC  += $(BOARDINC)
