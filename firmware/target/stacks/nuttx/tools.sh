#!/bin/bash
# The build of NuttX needs kconfig-frontends (README Section 1.3). Where the
# package is not installed, this fetches it and unpacks it below
# .work/tools/nuttx, without installing it: firmware/target/stacks/nuttx/tools.sh
set -euo pipefail
dir="$LAB/.work/tools/nuttx"
mkdir -p "$dir"
cd "$dir"
rm -rf kconfig-frontends kconfig-frontends_*.deb
apt-get download kconfig-frontends
dpkg -x kconfig-frontends_*.deb kconfig-frontends
ls kconfig-frontends_*.deb
