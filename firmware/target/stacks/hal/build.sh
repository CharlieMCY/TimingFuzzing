#!/bin/bash
# Builds the target firmware for one driver of ST's HAL, called by firmware/target/build.sh:
#   firmware/target/stacks/hal/build.sh <adapter> <version label> [<patch>...]
# ST's HAL and ST's start-up code, compiled as they are. Patches have paths
# below $WS, like st/stm32l4xx-hal-driver/Src/..., and change a copy of the HAL.
set -euo pipefail
adapter=$1 version=$2
shift 2
here="$(dirname "$(realpath "$0")")"
target="$(realpath "$here/../..")"
build="$OUT/$adapter-$version"
hal="$WS/st/stm32l4xx-hal-driver" device="$WS/st/cmsis-device-l4"

rm -rf "$build"
mkdir -p "$build"
cp -r "$hal/Src" "$hal/Inc" "$build"
cp "$hal/Inc/stm32l4xx_hal_conf_template.h" "$build/Inc/stm32l4xx_hal_conf.h"
for patch in "$@"; do
  patch -d "$build/Src" -p4 --no-backup-if-mismatch < "$patch"
done
sources=()
for source in "$build"/Src/stm32l4xx_hal*.c; do
  case "$source" in *template*) ;; *) sources+=("$source") ;; esac
done
arm-none-eabi-gcc -mcpu=cortex-m4 -mthumb -O2 -g -ffunction-sections -fdata-sections \
  -DUSE_HAL_DRIVER -DSTM32L496xx -DLAB_BUILD="\"$adapter-$version\"" -I "$target/core" -I "$target/../common" \
  -I "$build/Inc" -I "$device/Include" -I "$WS/modules/hal/cmsis/CMSIS/Core/Include" -nostartfiles -Wl,--gc-sections \
  -T "$target/../minimal/hal.ld" "$target/core/core.c" "$target/core/control.c" "$here/board.c" "$LAB_ADAPTER/adapter.c" \
  "$target/../common/proto.c" "${sources[@]}" "$device/Source/Templates/system_stm32l4xx.c" \
  "$device/Source/Templates/gcc/startup_stm32l496xx.s" -o "$build/image.elf" > "$build.log" 2>&1 ||
  { grep -E 'error|Error' -A 5 "$build.log" | head -n 40; exit 1; }
grep -E 'warning:' "$build.log" | sort -u || true
arm-none-eabi-objcopy -O ihex "$build/image.elf" "$build/image.hex"
rm -rf "$build/Src" "$build/Inc"
sha256sum "$build/image.hex"
