#!/bin/bash
# Builds the target firmware for one driver (README Section 2.3):
#   firmware/target/build.sh <adapter> <version label> [<patch>...]
# ZEPHYR_BASE selects the Zephyr tree, $WS/zephyr by default. Patches have paths
# below $WS, like zephyr/drivers/... or modules/hal/..., and change a linked copy.
# An adapter of another framework, <framework>-<driver>, is built by
# stacks/<framework>/build.sh with the same arguments.
set -euo pipefail
adapter=$1 version=$2
here="$(dirname "$(realpath "$0")")"
case "$adapter" in
  hal-*|zephyr-*) ;;
  *) exec "$here/stacks/${adapter%%-*}/build.sh" "$@" ;;
esac
shift 2
build="$OUT/$adapter-$version"
zephyr="${ZEPHYR_BASE:-$WS/zephyr}"
modules="$WS/modules"

rm -rf "$build"
mkdir -p "$build"
if [ $# -gt 0 ]; then
  copy="$build.src"
  rm -rf "$copy"
  mkdir -p "$copy"
  cp -al "$zephyr" "$copy/zephyr"
  cp -al "$modules" "$copy/modules"
  for patch in "$@"; do
    patch -d "$copy" -p1 --no-backup-if-mismatch < "$patch"
  done
  zephyr="$copy/zephyr" modules="$copy/modules"
fi

run() {
  "$@" > "$build.log" 2>&1 || { grep -E 'error|Error' -A 5 "$build.log" | head -n 40; exit 1; }
}
ZEPHYR_BASE="$zephyr" run cmake -G Ninja -S "$here" -B "$build" \
  -DBOARD=pandora_stm32l496 -DBOARD_ROOT="$BOARD_ROOT" -DADAPTER="$adapter" -DLAB_VERSION="$version" \
  -DZephyr_DIR="$zephyr/share/zephyr-package/cmake" \
  -DZEPHYR_MODULES="$modules/hal/cmsis;$modules/hal/cmsis_6;$modules/hal/stm32;$modules/lib/picolibc"
ZEPHYR_BASE="$zephyr" run cmake --build "$build" -j 4
grep -E 'warning:' "$build.log" | sort -u || true
sha256sum "$build/zephyr/zephyr.hex"
rm -rf "$build.src"
