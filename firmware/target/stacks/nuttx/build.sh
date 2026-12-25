#!/bin/bash
# Builds the target firmware for one driver of NuttX, called by firmware/target/build.sh:
#   firmware/target/stacks/nuttx/build.sh <adapter> <version label> [<patch>...]
# Patches have paths below $WS, like nuttx/arch/arm/src/stm32l4/..., and change a
# linked copy. NuttX builds inside its source tree, so every build is made in a
# linked copy, $OUT/<adapter>-<version>.src: $WS/nuttx and $WS/nuttx-apps stay as
# they are. The build needs kconfig-frontends: the installed package, or the one
# that stacks/nuttx/tools.sh unpacks.
# With LAB_PROGRAM, the folder of an application of NuttX with its board.c and its
# defconfig, it builds that application in place of the bench (firmware/minimal/build.sh).
set -euo pipefail
adapter=$1 version=$2
shift 2
here="$(dirname "$(realpath "$0")")"
target="$(realpath "$here/../..")"
build="$OUT/$adapter-$version"
copy="$build.src"
tools="$LAB/.work/tools/nuttx/kconfig-frontends/usr"

if ! command -v kconfig-tweak > /dev/null; then
  [ -x "$tools/bin/kconfig-tweak" ] || { echo "kconfig-frontends is missing: run $here/tools.sh" >&2; exit 1; }
  export PATH="$PATH:$tools/bin" LD_LIBRARY_PATH="$(echo "$tools"/lib/*)${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
fi

rm -rf "$build" "$copy"
mkdir -p "$build" "$copy"
for tree in nuttx nuttx-apps; do
  cp -al "$WS/$tree" "$copy/$tree"
  rm -rf "$copy/$tree/.git"
done
for patch in "$@"; do
  patch -d "$copy" -p1 --no-backup-if-mismatch < "$patch"
done

# Our board, our application and the configuration: that of the board, then
# that of the adapter if it has one. A program brings its own application and
# configuration. The board code of the driver is board.c of the adapter or of
# the program; an adapter without one registers no device.
cp -r "$here/board" "$copy/board"
if [ -n "${LAB_PROGRAM:-}" ]; then
  cp -r "$LAB_PROGRAM" "$copy/nuttx-apps/external"
  cp "$LAB_PROGRAM/defconfig" "$copy/board/configs/bench/defconfig"
  export LAB_BOARD="$LAB_PROGRAM"
else
  cp -r "$here/app" "$copy/nuttx-apps/external"
  [ ! -e "$LAB_ADAPTER/defconfig" ] || cat "$LAB_ADAPTER/defconfig" >> "$copy/board/configs/bench/defconfig"
  export LAB_BOARD="$LAB_ADAPTER"
  [ -e "$LAB_BOARD/board.c" ] || LAB_BOARD="$here/board/none"
fi

export LAB_TARGET="$target" LAB_WS="$WS" LAB_BUILD="$adapter-$version"
run() {
  "$@" >> "$build.log" 2>&1 || { grep -E 'error|Error' -A 5 "$build.log" | head -n 40; exit 1; }
}
: > "$build.log"
cd "$copy/nuttx"
run tools/configure.sh -l -a ../nuttx-apps ../board/configs/bench
run make -j 4 CROSSDEV=arm-none-eabi-
cp nuttx "$build/image.elf"
cp nuttx.hex "$build/image.hex"
cp .config "$build/config"

# The build must not have changed the sources through a link.
for tree in nuttx nuttx-apps; do
  [ -z "$(git -C "$WS/$tree" status --porcelain)" ] ||
    { echo "$tree: the build changed $WS/$tree, see: git -C $WS/$tree status" >&2; exit 1; }
done
grep -E 'warning:' "$build.log" | sort -u || true
sha256sum "$build/image.hex"
rm -rf "$build.src"
