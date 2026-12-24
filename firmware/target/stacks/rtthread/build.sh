#!/bin/bash
# Builds the target firmware for one driver of RT-Thread (README Section 2.3):
#   firmware/target/stacks/rtthread/build.sh <adapter> <version label> [<patch>...]
# With LAB_PROGRAM, the folder of a program with main(), it builds that program in place
# of the bench (firmware/minimal/build.sh).
# Patches have paths below $WS, like rtthread/components/... or
# rtthread-packages/stm32l4_hal_driver/..., and change a linked copy.
# RT-Thread builds with scons: the first build installs it (requirements.txt).
set -euo pipefail
adapter=$1 version=$2
shift 2
here="$(dirname "$(realpath "$0")")"
build="$OUT/$adapter-$version"
rtthread="$WS/rtthread" packages="$WS/rtthread-packages"
tools="$LAB/.work/tools/rtthread"

[ -x "$tools/bin/scons" ] || { python3 -m venv "$tools" && "$tools/bin/pip" install -q -r "$here/requirements.txt"; }

rm -rf "$build"
mkdir -p "$build"
if [ $# -gt 0 ]; then
  copy="$build.src"
  rm -rf "$copy"
  mkdir -p "$copy"
  cp -al "$rtthread" "$copy/rtthread"
  cp -al "$packages" "$copy/rtthread-packages"
  for patch in "$@"; do
    patch -d "$copy" -p1 --no-backup-if-mismatch < "$patch"
  done
  rtthread="$copy/rtthread" packages="$copy/rtthread-packages"
fi

# scons writes into the folder of the board support package: it works on a copy.
# An adapter or a program can add options of its own to the configuration.
cp -r "$here/bsp" "$build/bsp"
options="${LAB_PROGRAM:-$here/../../adapters/$adapter}/rtconfig.h"
[ ! -e "$options" ] || sed -i "/^#endif/e cat '$options'" "$build/bsp/rtconfig.h"
(cd "$build/bsp" && RTT_ROOT="$rtthread" RTT_PACKAGES="$packages" RTT_CC=gcc RTT_CC_PREFIX=arm-zephyr-eabi- \
  RTT_EXEC_PATH="$ZEPHYR_SDK_INSTALL_DIR/arm-zephyr-eabi/bin" LAB_TARGET="$(realpath "$here/../..")" \
  LAB_ADAPTER="$adapter" LAB_VERSION="$version" LAB_PROGRAM="${LAB_PROGRAM:-}" "$tools/bin/scons" -j 4) > "$build.log" 2>&1 ||
  { grep -E 'error|Error' -A 5 "$build.log" | head -n 40; exit 1; }
cp "$build/bsp/rt-thread.elf" "$build/image.elf"
cp "$build/bsp/rt-thread.hex" "$build/image.hex"
grep -E 'warning:' "$build.log" | sort -u || true
sha256sum "$build/image.hex"
rm -rf "$build.src"
