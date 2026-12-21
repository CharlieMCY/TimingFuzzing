# Toolchain of the board support package, after bsp/stm32/stm32l496-st-nucleo of
# RT-Thread: GCC only, optimized, and the prefix of the compiler from the
# environment (RTT_CC_PREFIX), as the path already is (RTT_EXEC_PATH).
import os

ARCH = 'arm'
CPU = 'cortex-m4'
CROSS_TOOL = 'gcc'
PLATFORM = 'gcc'
BSP_LIBRARY_TYPE = None

EXEC_PATH = os.getenv('RTT_EXEC_PATH') or '/usr/bin'
PREFIX = os.getenv('RTT_CC_PREFIX') or 'arm-none-eabi-'

CC = PREFIX + 'gcc'
AS = PREFIX + 'gcc'
AR = PREFIX + 'ar'
CXX = PREFIX + 'g++'
LINK = PREFIX + 'gcc'
TARGET_EXT = 'elf'
SIZE = PREFIX + 'size'
OBJDUMP = PREFIX + 'objdump'
OBJCPY = PREFIX + 'objcopy'

DEVICE = ' -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard -ffunction-sections -fdata-sections'
CFLAGS = DEVICE + ' -Dgcc -O2 -g'
AFLAGS = ' -c' + DEVICE + ' -x assembler-with-cpp -Wa,-mimplicit-it=thumb -g'
LFLAGS = DEVICE + ' -Wl,--gc-sections,-Map=rt-thread.map,-cref,-u,Reset_Handler -T board/linker_scripts/link.lds'

CPATH = ''
LPATH = ''

CXXFLAGS = CFLAGS

POST_ACTION = OBJCPY + ' -O ihex $TARGET rt-thread.hex\n' + SIZE + ' $TARGET \n'
