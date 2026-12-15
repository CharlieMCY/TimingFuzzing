# Environment for every new terminal (README Section 2.3).
# Usage, from any directory:  source /path/to/STMFuzzing/env.sh
#
# LAB is derived from the location of this file, so the repository can live
# anywhere. The host architecture comes from `uname -m` (aarch64 on the
# reference bench), which selects the matching Zephyr SDK host tools.

LAB="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export LAB
export WS="$LAB/.work/z1"
export OUT="$LAB/build"
export FIX=ccf07d45b531ec54cd2fb1eead901c480eecf062
export OLD=56446ffbe80d449628219d3ebe1b4f213ab100f4
export ZEPHYR_SDK_INSTALL_DIR="$LAB/.work/zephyr-sdk-0.17.0"
export ZEPHYR_TOOLCHAIN_VARIANT=zephyr
export SDKHOST="$ZEPHYR_SDK_INSTALL_DIR/sysroots/$(uname -m)-pokysdk-linux/usr"
export OCD="$SDKHOST/bin/openocd"
export OPENOCD_SCRIPTS="$SDKHOST/share/openocd/scripts"
unset ZEPHYR_BASE Zephyr_DIR

if [ -f "$LAB/.venv/bin/activate" ]; then
  source "$LAB/.venv/bin/activate"
else
  echo "env.sh: $LAB/.venv is missing; create it first (README Section 2.2)" >&2
fi

case ":$PATH:" in
  *":$ZEPHYR_SDK_INSTALL_DIR/arm-zephyr-eabi/bin:"*) ;;
  *) export PATH="$ZEPHYR_SDK_INSTALL_DIR/arm-zephyr-eabi/bin:$PATH" ;;
esac

cd "$LAB"
