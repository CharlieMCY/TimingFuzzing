#!/bin/bash
# Builds the target firmware with one adapter:
#   firmware/target/build.sh <adapter> <version label>
# The image is $OUT/<adapter>-<version label>/image.hex.
set -euo pipefail
adapter=$1 version=$2
here="$(dirname "$(realpath "$0")")"
build="$OUT/$adapter-$version"
device="$WS/st/cmsis-device-l4"
[ -e "$here/adapters/$adapter/adapter.c" ] || { echo "no adapter $adapter in $here/adapters" >&2; exit 1; }

case "$adapter" in
none)
  # Without a framework: ST's start-up code and the program of firmware/target/bare.
  mkdir -p "$build"
  arm-none-eabi-gcc -mcpu=cortex-m4 -mthumb -O2 -g -Wall -Wextra -ffunction-sections -fdata-sections \
    -DSTM32L496xx -DBUILD="\"$adapter-$version\"" -I "$here/core" -I "$here/../common" -I "$device/Include" \
    -I "$WS/modules/hal/cmsis/CMSIS/Core/Include" -nostartfiles -Wl,--gc-sections -T "$here/../minimal/hal.ld" \
    "$here/core/core.c" "$here/bare/board.c" "$here/adapters/$adapter/adapter.c" "$here/../common/proto.c" \
    "$device/Source/Templates/system_stm32l4xx.c" "$device/Source/Templates/gcc/startup_stm32l496xx.s" \
    -o "$build/image.elf"
  arm-none-eabi-objcopy -O ihex "$build/image.elf" "$build/image.hex"
  ;;
*)
  echo "no build for $adapter yet" >&2
  exit 1
  ;;
esac
sha256sum "$build/image.hex"
