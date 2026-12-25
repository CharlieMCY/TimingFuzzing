#!/bin/bash
# Builds the target firmware for one driver of ChibiOS, called by firmware/target/build.sh:
#   firmware/target/stacks/chibios/build.sh <adapter> <version label> [<patch>...]
# With LAB_PROGRAM, the folder of a program with main(), it builds that program in place
# of the bench (firmware/minimal/build.sh).
# Patches have paths below $WS, like chibios/os/hal/..., and change a linked copy.
set -euo pipefail
adapter=$1 version=$2
shift 2
here="$(dirname "$(realpath "$0")")"
build="$OUT/$adapter-$version"
chibios="$WS/chibios"

rm -rf "$build"
mkdir -p "$build"
if [ $# -gt 0 ]; then
  copy="$build.src"
  rm -rf "$copy"
  mkdir -p "$copy"
  cp -al "$chibios" "$copy/chibios"
  for patch in "$@"; do
    patch -d "$copy" -p1 --no-backup-if-mismatch < "$patch"
  done
  chibios="$copy/chibios"
fi

make -C "$here" -j 4 TRGT=arm-none-eabi- CHIBIOS="$chibios" HERE="$here" TARGET="$(realpath "$here/../..")" \
  ADAPTER="$adapter" VERSION="$version" BUILD="$build" PROGRAM="${LAB_PROGRAM:-}" > "$build.log" 2>&1 ||
  { grep -E 'error|Error' -A 5 "$build.log" | head -n 40; exit 1; }
grep -E 'warning:' "$build.log" | sort -u || true
sha256sum "$build/image.hex"
rm -rf "$build.src"
