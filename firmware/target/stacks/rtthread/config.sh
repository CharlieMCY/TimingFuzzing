#!/bin/bash
# Writes bsp/rtconfig.h anew from bsp/defconfig and the Kconfig files, with the
# configuration tool of RT-Thread, as its `scons --defconfig` does in a board
# support package: firmware/target/stacks/rtthread/config.sh
# Needed after a change of bsp/defconfig, of a Kconfig file or of the sources.
set -euo pipefail
here="$(dirname "$(realpath "$0")")"
tools="$LAB/.work/tools/rtthread"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

[ -x "$tools/bin/scons" ] || { python3 -m venv "$tools" && "$tools/bin/pip" install -q -r "$here/requirements.txt"; }

# The package index in the layout of the tool: it names the packages of the HAL.
mkdir "$work/env"
ln -s "$WS/rtthread-index" "$work/env/packages"
echo 'source "$PKGS_DIR/packages/Kconfig"' > "$work/env/Kconfig"

cp -r "$here/bsp" "$work/bsp"
cp "$here/bsp/defconfig" "$work/bsp/.config"
: > "$work/bsp/rtconfig.h" # the tool reads the file before it writes it
(cd "$work/bsp" && RTT_ROOT="$WS/rtthread" PKGS_DIR="$work/env" "$tools/bin/scons" --defconfig)
cp "$work/bsp/rtconfig.h" "$here/bsp/rtconfig.h"
grep -c '^#define' "$here/bsp/rtconfig.h"
