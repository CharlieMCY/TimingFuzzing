#!/bin/bash
# Builds the target firmware for one driver of Zephyr, called by firmware/target/build.sh:
#   firmware/target/stacks/zephyr/build.sh <adapter> <version label> [<patch>...]
# ZEPHYR_BASE selects the Zephyr tree, $WS/zephyr by default. Patches have paths
# below $WS, like zephyr/drivers/... or modules/hal/..., and change a linked copy.
set -euo pipefail
adapter=$1 version=$2
shift 2
here="$(dirname "$(realpath "$0")")"
build="$OUT/$adapter-$version"
zephyr="${ZEPHYR_BASE:-$WS/zephyr}"
modules="$WS/modules"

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

{ ZEPHYR_BASE="$zephyr" cmake -G Ninja -S "$here" -B "$build" -DBOARD=pandora_stm32l496 -DBOARD_ROOT="$BOARD_ROOT" \
    -DLAB_ADAPTER="$LAB_ADAPTER" -DLAB_BUILD="$adapter-$version" -DZephyr_DIR="$zephyr/share/zephyr-package/cmake" \
    -DZEPHYR_MODULES="$modules/hal/cmsis;$modules/hal/cmsis_6;$modules/hal/stm32;$modules/lib/picolibc" &&
  ZEPHYR_BASE="$zephyr" cmake --build "$build" -j 4; } > "$build.log" 2>&1 ||
  { grep -E 'error|Error' -A 5 "$build.log" | head -n 40; exit 1; }
grep -E 'warning:' "$build.log" | sort -u || true
cp "$build/zephyr/zephyr.hex" "$build/image.hex"
rm -rf "$build.src"
sha256sum "$build/image.hex"
