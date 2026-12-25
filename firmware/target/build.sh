#!/bin/bash
# Builds the target firmware with one adapter:
#   firmware/target/build.sh <adapter> <version label> [<patch>...]
# The image is $OUT/<adapter>-<version label>/image.hex.
#
# An adapter <framework>-<driver> is the folder adapters/<framework>-<driver>,
# built by stacks/<framework>/build.sh. <framework>-none is the adapter `none`,
# which has no driver, in that framework, and `none` alone is without a
# framework: ST's start-up code and the program of firmware/target/bare.
# Patches have paths below $WS and change a copy of the sources.
set -euo pipefail
adapter=$1 version=$2
here="$(dirname "$(realpath "$0")")"
export LAB_ADAPTER="$here/adapters/$adapter"
[ "${adapter##*-}" = none ] && LAB_ADAPTER="$here/adapters/none"
[ -e "$LAB_ADAPTER/adapter.c" ] || [ -e "$LAB_ADAPTER/adapter.cpp" ] || { echo "no adapter in $LAB_ADAPTER" >&2; exit 1; }

if [ "$adapter" != none ]; then
  stack="$here/stacks/${adapter%%-*}"
  [ -x "$stack/build.sh" ] || { echo "no framework for $adapter in $here/stacks" >&2; exit 1; }
  exec "$stack/build.sh" "$@"
fi

build="$OUT/$adapter-$version"
device="$WS/st/cmsis-device-l4"
mkdir -p "$build"
arm-none-eabi-gcc -mcpu=cortex-m4 -mthumb -O2 -g -Wall -Wextra -ffunction-sections -fdata-sections \
  -DSTM32L496xx -DLAB_BUILD="\"$adapter-$version\"" -I "$here/core" -I "$here/../common" -I "$device/Include" \
  -I "$WS/modules/hal/cmsis/CMSIS/Core/Include" -nostartfiles -Wl,--gc-sections -T "$here/../minimal/hal.ld" \
  "$here/core/core.c" "$here/core/control.c" "$here/bare/board.c" "$LAB_ADAPTER/adapter.c" "$here/../common/proto.c" \
  "$device/Source/Templates/system_stm32l4xx.c" "$device/Source/Templates/gcc/startup_stm32l496xx.s" \
  -o "$build/image.elf"
arm-none-eabi-objcopy -O ihex "$build/image.elf" "$build/image.hex"
sha256sum "$build/image.hex"
