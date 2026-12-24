#!/bin/bash
# Builds the target firmware for one driver of RIOT (README Section 2.3):
#   firmware/target/stacks/riot/build.sh <adapter> <version label> [<patch>...]
# With LAB_PROGRAM, the folder of an application of RIOT, it builds that application in
# place of the bench (firmware/minimal/build.sh).
# Patches have paths below $WS, like riot/cpu/stm32/... or
# riot-packages/stm32cmsis/l4/..., and change a linked copy. RIOT writes files
# into its source tree when it builds, so every build is made in a linked copy,
# which is removed after the build: $WS/riot and $WS/riot-packages stay as they
# are.
set -euo pipefail
adapter=$1 version=$2
shift 2
here="$(dirname "$(realpath "$0")")"
target="$(realpath "$here/../..")"
build="$OUT/$adapter-$version"
copy="$build.src"

rm -rf "$build" "$copy"
trap 'rm -rf "$copy"' EXIT
mkdir -p "$build" "$copy/riot-packages/cmsis/CMSIS/Core" "$copy/riot-packages/stm32cmsis"
cp -al "$WS/riot" "$copy/riot"
rm -rf "$copy/riot/.git"

# The two packages that the build needs, the headers of the CPU and of the chip,
# at the commits that RIOT names in pkg/*/Makefile. RIOT takes them from a local
# folder (pkg/local.mk) and then leaves its own patches to us. Of CMSIS it uses
# this one folder, which none of its patches changes.
cp -al "$WS/riot-packages/cmsis/CMSIS/Core/Include" "$copy/riot-packages/cmsis/CMSIS/Core/Include"
cp -al "$WS/riot-packages/stm32cmsis/l4" "$copy/riot-packages/stm32cmsis/l4"
rm -rf "$copy/riot-packages/stm32cmsis/l4/.git"
for patch in "$copy"/riot/pkg/stm32cmsis/patches/l4/*.patch; do
  patch -s -d "$copy/riot-packages/stm32cmsis/l4" -p1 --no-backup-if-mismatch < "$patch"
done
for patch in "$@"; do
  patch -d "$copy" -p1 --no-backup-if-mismatch < "$patch"
done
export PKG_SOURCE_LOCAL_CMSIS="$copy/riot-packages/cmsis"
export PKG_SOURCE_LOCAL_STM32CMSIS="$copy/riot-packages/stm32cmsis/l4"
export GIT_ALLOW_PROTOCOL=none # a package that is not here stops the build

export LC_ALL=C CC_NOCOLOR=1 # RIOT links the object files in the order of sort
export RIOTBASE="$copy/riot" BINDIRBASE="$build/bin" TARGET_ARCH_CORTEXM=arm-zephyr-eabi
export LAB_TARGET="$target" LAB_ADAPTER="$adapter" LAB_VERSION="$version"
{
  make -C "${LAB_PROGRAM:-$here/app}" -j 2 all &&
  cp "$build"/bin/*/*.elf "$build/image.elf" &&
  cp "$build"/bin/*/*.map "$build/image.map" &&
  arm-zephyr-eabi-objcopy -O ihex "$build/image.elf" "$build/image.hex"
} > "$build.log" 2>&1 || { grep -E 'error|Error' -A 5 "$build.log" | head -n 40; exit 1; }
rm -rf "$build/bin"

# The build must not have changed the sources through a link.
for tree in riot riot-packages/cmsis riot-packages/stm32cmsis/l4; do
  [ -z "$(git -C "$WS/$tree" status --porcelain)" ] ||
    { echo "$tree: the build changed $WS/$tree, see: git -C $WS/$tree status" >&2; exit 1; }
done
grep -E 'warning:' "$build.log" | sort -u || true
sha256sum "$build/image.hex"
