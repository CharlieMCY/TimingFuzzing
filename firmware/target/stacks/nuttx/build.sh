#!/bin/bash
# Builds the target firmware for one driver of NuttX (README Section 2.3):
#   firmware/target/stacks/nuttx/build.sh <adapter> <version label> [<patch>...]
# Patches have paths below $WS, like nuttx/arch/arm/src/stm32l4/..., and change a
# linked copy. NuttX builds inside its source tree, so every build is made in a
# linked copy, $OUT/<adapter>-<version>.src: $WS/nuttx and $WS/nuttx-apps stay as
# they are. The build needs kconfig-frontends: the installed package, or the one
# that stacks/nuttx/tools.sh unpacks.
# With LAB_PROGRAM, the folder of an application of NuttX with its board.c and its
# defconfig, it builds that application in place of the bench, and with LAB_NUTTX, the
# ending of other folders of sources such as -master, from $WS/nuttx-master and
# $WS/nuttx-apps-master (firmware/minimal/build.sh).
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
  cp -al "$WS/$tree${LAB_NUTTX:-}" "$copy/$tree"
  rm -rf "$copy/$tree/.git"
done
for patch in "$@"; do
  patch -d "$copy" -p1 --no-backup-if-mismatch < "$patch"
done

# Our board, our application and the configuration: that of the board, then
# that of the adapter. A program brings its own application and configuration.
cp -r "$here/board" "$copy/board"
if [ -n "${LAB_PROGRAM:-}" ]; then
  cp -r "$LAB_PROGRAM" "$copy/nuttx-apps/external"
  cp "$LAB_PROGRAM/defconfig" "$copy/board/configs/bench/defconfig"
else
  cp -r "$here/app" "$copy/nuttx-apps/external"
  cat "$here/board/configs/bench/defconfig" "$target/adapters/$adapter/defconfig" \
    > "$copy/board/configs/bench/defconfig"
fi

export LAB_TARGET="$target" LAB_WS="$WS" LAB_ADAPTER="$adapter" LAB_VERSION="$version"
export LAB_BOARD="${LAB_PROGRAM:-$target/adapters/$adapter}" # the folder of board.c
run() {
  "$@" >> "$build.log" 2>&1 || { grep -E 'error|Error' -A 5 "$build.log" | head -n 40; exit 1; }
}
: > "$build.log"
cd "$copy/nuttx"
run tools/configure.sh -l -a ../nuttx-apps ../board/configs/bench
run make -j 4 CROSSDEV=arm-zephyr-eabi-
cp nuttx "$build/image.elf"
cp nuttx.hex "$build/image.hex"
cp .config "$build/config"

# The build must not have changed the sources through a link.
for tree in "nuttx${LAB_NUTTX:-}" "nuttx-apps${LAB_NUTTX:-}"; do
  [ -z "$(git -C "$WS/$tree" status --porcelain)" ] ||
    { echo "$tree: the build changed $WS/$tree, see: git -C $WS/$tree status" >&2; exit 1; }
done
grep -E 'warning:' "$build.log" | sort -u || true
sha256sum "$build/image.hex"
rm -rf "$build.src"
