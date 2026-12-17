#!/bin/bash
# Builds the minimal program for one driver of the HAL (README Section 5.4):
#   firmware/minimal/build.sh <driver> <version label> [<patch>...]
# Drivers: uart usart irda smartcard spi i2c qspi. Patches change a copy of the HAL.
set -euo pipefail
driver=$1 build="$OUT/minimal-$1-$2"
shift 2
here="$(dirname "$(realpath "$0")")"
hal="$WS/st/stm32l4xx-hal-driver" device="$WS/st/cmsis-device-l4"

rm -rf "$build"
mkdir -p "$build"
cp -r "$hal/Src" "$hal/Inc" "$build"
cp "$hal/Inc/stm32l4xx_hal_conf_template.h" "$build/Inc/stm32l4xx_hal_conf.h"
for patch in "$@"; do
  patch -d "$build/Src" -p8 --no-backup-if-mismatch < "$patch"
done

sources=()
for part in "" _cortex _dma _flash _flash_ex _gpio _pwr _pwr_ex _rcc _rcc_ex "_$driver"; do
  sources+=("$build/Src/stm32l4xx_hal$part.c")
done
[ ! -e "$build/Src/stm32l4xx_hal_${driver}_ex.c" ] || sources+=("$build/Src/stm32l4xx_hal_${driver}_ex.c")
arm-zephyr-eabi-gcc -mcpu=cortex-m4 -mthumb -O2 -g -ffunction-sections -fdata-sections \
  -DUSE_HAL_DRIVER -DSTM32L496xx "-D${driver^^}" \
  -I "$build/Inc" -I "$device/Include" -I "$WS/modules/hal/cmsis/CMSIS/Core/Include" \
  -nostartfiles -Wl,--gc-sections -T "$here/link.ld" \
  "$here/main.c" "${sources[@]}" "$device/Source/Templates/system_stm32l4xx.c" \
  "$device/Source/Templates/gcc/startup_stm32l496xx.s" -o "$build/minimal.elf"
arm-zephyr-eabi-objcopy -O ihex "$build/minimal.elf" "$build/minimal.hex"
