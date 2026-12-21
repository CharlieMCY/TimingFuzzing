#!/bin/bash
# Builds the target firmware for one CMSIS-Driver for STM32 (README Section 2.3):
#   firmware/target/stacks/cmsis/build.sh <adapter> <version label> [<patch>...]
# The driver lies on ST's HAL, which is part of the build. Patches have paths
# below $WS, like cmsis/driver-stm32/Drivers/... or st/stm32l4xx-hal-driver/Src/...,
# and change a linked copy.
set -euo pipefail
adapter=$1 version=$2
shift 2
here="$(dirname "$(realpath "$0")")"
target="$(realpath "$here/../..")"
build="$OUT/$adapter-$version"
cmsis="$WS/cmsis" st="$WS/st"

# The second word of the adapter names the driver: its source file, the HAL
# modules below it, and its settings for this board in cfg/<driver>.
driver=${adapter#cmsis-}
driver=${driver%%-*}
case "$driver" in
  usart) shim=USART modules="uart uart_ex" ;;
  spi) shim=SPI modules="spi spi_ex" ;;
  *) echo "$adapter: no settings for the driver '$driver' in $here/cfg" >&2; exit 1 ;;
esac

rm -rf "$build"
mkdir -p "$build"
if [ $# -gt 0 ]; then
  copy="$build.src"
  rm -rf "$copy"
  mkdir -p "$copy"
  cp -al "$cmsis" "$copy/cmsis"
  cp -al "$st" "$copy/st"
  for patch in "$@"; do
    patch -d "$copy" -p1 --no-backup-if-mismatch < "$patch"
  done
  cmsis="$copy/cmsis" st="$copy/st"
fi
hal="$st/stm32l4xx-hal-driver" device="$st/cmsis-device-l4"

# The settings of the HAL are ST's template, as it is.
cp "$hal/Inc/stm32l4xx_hal_conf_template.h" "$build/stm32l4xx_hal_conf.h"

sources=("$device/Source/Templates/gcc/startup_stm32l496xx.s" "$device/Source/Templates/system_stm32l4xx.c")
for part in "" _cortex _dma _flash _flash_ex _gpio _pwr _pwr_ex _rcc _rcc_ex $(printf ' _%s' $modules); do
  sources+=("$hal/Src/stm32l4xx_hal$part.c")
done
sources+=("$cmsis/driver-stm32/Drivers/${shim}_STM32.c" "$here/cfg/$driver/mx.c" "$here/glue.c"
          "$target/core/control.c" "$target/../common/proto.c" "$target/adapters/$adapter/adapter.c")
flags=(-mcpu=cortex-m4 -mthumb -O2 -g -ffunction-sections -fdata-sections -Wall -Wextra
       -DUSE_HAL_DRIVER -DSTM32L496xx "-DLAB_BUILD=\"$adapter-$version\""
       -I "$build" -I "$here/cfg/$driver" -I "$cmsis/driver-stm32/Drivers"
       -I "$cmsis/cmsis-6/CMSIS/Driver/Include" -I "$cmsis/cmsis-6/CMSIS/Core/Include"
       -I "$hal/Inc" -I "$device/Include" -I "$target/core" -I "$target/../common")

# The bench core is compiled as it is. Its main() gets the name bench_main: the
# main() of this framework starts the HAL first (glue.c).
{
  arm-zephyr-eabi-gcc "${flags[@]}" -Dmain=bench_main -c "$target/core/bench.c" -o "$build/bench.o" &&
  arm-zephyr-eabi-gcc "${flags[@]}" -nostartfiles -Wl,--gc-sections "-Wl,-Map=$build/image.map" -T "$here/link.ld" \
    "$build/bench.o" "${sources[@]}" -o "$build/image.elf" &&
  arm-zephyr-eabi-objcopy -O ihex "$build/image.elf" "$build/image.hex" &&
  arm-zephyr-eabi-size "$build/image.elf"
} > "$build.log" 2>&1 || { grep -E 'error|Error' -A 5 "$build.log" | head -n 40; exit 1; }
grep -E 'warning:' "$build.log" | sort -u || true
sha256sum "$build/image.hex"
rm -rf "$build.src"
