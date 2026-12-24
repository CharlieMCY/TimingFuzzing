#!/bin/bash
# Builds the minimal program of one driver (README Section 5.4):
#   firmware/minimal/build.sh <driver> <version label> [<patch>...]
# The image is $OUT/minimal-<driver>-<version label>/image.hex. Patches are those of
# firmware/target/build.sh, with paths below $WS, and change a copy of the sources.
set -euo pipefail
driver=$1 version=$2
shift 2
here="$(dirname "$(realpath "$0")")"
build="$OUT/minimal-$driver-$version"
[ -e "$here/$driver/main.c" ] || [ -e "$here/$driver/main.cpp" ] || { echo "no program for $driver in $here" >&2; exit 1; }

case "$driver" in
hal-*)
  # ST's HAL and ST's start-up code, compiled as they are.
  hal="$WS/st/stm32l4xx-hal-driver" device="$WS/st/cmsis-device-l4"
  rm -rf "$build"
  mkdir -p "$build"
  cp -r "$hal/Src" "$hal/Inc" "$build"
  cp "$hal/Inc/stm32l4xx_hal_conf_template.h" "$build/Inc/stm32l4xx_hal_conf.h"
  for patch in "$@"; do
    patch -d "$build/Src" -p8 --no-backup-if-mismatch < "$patch"
  done
  sources=()
  for part in "" _cortex _dma _flash _flash_ex _gpio _pwr _pwr_ex _rcc _rcc_ex _uart _uart_ex _usart _usart_ex \
              _spi _spi_ex _can; do
    sources+=("$build/Src/stm32l4xx_hal$part.c")
  done
  arm-zephyr-eabi-gcc -mcpu=cortex-m4 -mthumb -O2 -g -ffunction-sections -fdata-sections \
    -DUSE_HAL_DRIVER -DSTM32L496xx -I "$here" -I "$build/Inc" -I "$device/Include" \
    -I "$WS/modules/hal/cmsis/CMSIS/Core/Include" -nostartfiles -Wl,--gc-sections -T "$here/hal.ld" \
    "$here/$driver/main.c" "${sources[@]}" "$device/Source/Templates/system_stm32l4xx.c" \
    "$device/Source/Templates/gcc/startup_stm32l496xx.s" -o "$build/image.elf" > "$build.log" 2>&1 ||
    { grep -E 'error|Error' -A 5 "$build.log" | head -n 40; exit 1; }
  arm-zephyr-eabi-objcopy -O ihex "$build/image.elf" "$build/image.hex"
  rm -rf "$build/Src" "$build/Inc"
  ;;
zephyr-*)
  # An application of Zephyr for the board of this repository, as firmware/target/build.sh builds one.
  zephyr="${ZEPHYR_BASE:-$WS/zephyr}" modules="$WS/modules"
  rm -rf "$build" "$build.src"
  mkdir -p "$build"
  if [ $# -gt 0 ]; then
    mkdir -p "$build.src"
    cp -al "$zephyr" "$build.src/zephyr"
    cp -al "$modules" "$build.src/modules"
    for patch in "$@"; do
      patch -d "$build.src" -p1 --no-backup-if-mismatch < "$patch"
    done
    zephyr="$build.src/zephyr" modules="$build.src/modules"
  fi
  { ZEPHYR_BASE="$zephyr" cmake -G Ninja -S "$here/$driver" -B "$build" -DBOARD=pandora_stm32l496 \
      -DBOARD_ROOT="$BOARD_ROOT" -DZephyr_DIR="$zephyr/share/zephyr-package/cmake" \
      -DZEPHYR_MODULES="$modules/hal/cmsis;$modules/hal/stm32" &&
    ZEPHYR_BASE="$zephyr" cmake --build "$build" -j 4; } > "$build.log" 2>&1 ||
    { grep -E 'error|Error' -A 5 "$build.log" | head -n 40; exit 1; }
  cp "$build/zephyr/zephyr.hex" "$build/image.hex"
  rm -rf "$build.src"
  ;;
*)
  # An application of another framework, built by the script of that framework. The
  # program of NuttX is built with the newest NuttX, $WS/nuttx-master.
  [ "${driver%%-*}" != nuttx ] || export LAB_NUTTX=-master
  LAB_PROGRAM="$here/$driver" exec "$here/../target/stacks/${driver%%-*}/build.sh" "minimal-$driver" "$version" "$@"
  ;;
esac
sha256sum "$build/image.hex"
