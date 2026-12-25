#!/bin/bash
# Builds the target firmware for one driver of Mbed OS, called by firmware/target/build.sh:
#   firmware/target/stacks/mbed/build.sh <adapter> <version label> [<patch>...]
# With LAB_PROGRAM, the folder of a program of Mbed OS, it builds that program in place
# of the bench (firmware/minimal/build.sh).
# Patches have paths below $WS, like mbed/targets/TARGET_STM/..., and change a
# linked copy, which is removed after the build.
# Mbed OS builds with its own CMake files, which call its configuration tool. The
# first build installs the Python packages of that tool (requirements.txt). Apart
# from that a build downloads nothing: the submodules of Mbed OS that it needs are
# in their places in $WS/mbed.
set -euo pipefail
adapter=$1 version=$2
shift 2
here="$(dirname "$(realpath "$0")")"
build="$OUT/$adapter-$version"
copy="$build.src"
mbed="$WS/mbed"
tools="$LAB/.work/tools/mbed"
arm="$ARM_TOOLCHAIN/bin/arm-none-eabi"

[ -x "$tools/bin/pack-manager" ] || { python3 -m venv "$tools" && "$tools/bin/pip" install -q -r "$here/requirements.txt"; }

rm -rf "$build" "$copy"
mkdir -p "$build"
if [ $# -gt 0 ]; then
  mkdir -p "$copy"
  cp -al "$mbed" "$copy/mbed"
  for patch in "$@"; do
    patch -d "$copy" -p1 --no-backup-if-mismatch < "$patch"
  done
  mbed="$copy/mbed"
fi

# The tool runs from the sources and must not write its cache files there.
export PYTHONPATH="$mbed/tools/python" PYTHONDONTWRITEBYTECODE=1 PYTHONHASHSEED=0
{
  cmake -G Ninja -S "${LAB_PROGRAM:-$here}" -B "$build" -DMBED="$mbed" -DLAB_TARGET="$(realpath "$here/../..")" \
    -DLAB_ADAPTER="${LAB_ADAPTER:-}" -DLAB_BUILD="$adapter-$version" \
    -DCMAKE_C_COMPILER="$arm-gcc" -DCMAKE_CXX_COMPILER="$arm-g++" -DCMAKE_ASM_COMPILER="$arm-gcc" \
    -DCMAKE_OBJCOPY="$arm-objcopy" -DPython3_EXECUTABLE="$tools/bin/python" \
    -DMBED_CREATE_PYTHON_VENV=OFF -DMBED_MANAGE_SUBMODULES=OFF \
    -Dmbed_tools:STRING="$tools/bin/python;-m;mbed_tools.cli.main" \
    -Dmemap:STRING=true -Dmbedhtrun:STRING=true -Dambiq_svl:STRING=true &&
  cmake --build "$build" --target image -j 2 &&
  arm-none-eabi-size "$build/image.elf"
} > "$build.log" 2>&1 || { grep -E 'error|Error' -A 5 "$build.log" | head -n 40; exit 1; }
grep -E 'warning:' "$build.log" | sort -u || true
sha256sum "$build/image.hex"
rm -rf "$copy" "$build"/{mbed,board,CMakeFiles} # the object files take 440 MB
