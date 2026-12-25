# Environment for every new terminal (README Section 2.2).
# Usage, from the repository root:  source ./env.sh

LAB="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export LAB
export WS="$LAB/.work/z1"
export OUT="$LAB/build"
export BOARD_ROOT="$LAB"
export ARM_TOOLCHAIN="$LAB/.work/arm-gnu-toolchain-15.2.rel1-$(uname -m)-arm-none-eabi"
export ZEPHYR_TOOLCHAIN_VARIANT=gnuarmemb
export GNUARMEMB_TOOLCHAIN_PATH="$ARM_TOOLCHAIN"
export OPENOCD="$LAB/.work/xpack-openocd-0.12.0-7"
export OCD="$OPENOCD/bin/openocd"
export OPENOCD_SCRIPTS="$OPENOCD/openocd/scripts"
unset ZEPHYR_BASE Zephyr_DIR ZEPHYR_SDK_INSTALL_DIR

if [ -f "$LAB/.venv/bin/activate" ]; then
  source "$LAB/.venv/bin/activate"
else
  echo "env.sh: $LAB/.venv is missing; create it first (README Section 2.2)" >&2
fi

if [ -f "$LAB/configs/local.env" ]; then
  source "$LAB/configs/local.env"
fi

# OpenOCD on the target probe (TGT_SN, TGT_CFG), followed by the given
# arguments. It connects under reset: after power-on, a firmware that idles
# in WFI blocks a connection without reset.
tgt_ocd() {
  "$OCD" -s "$OPENOCD_SCRIPTS" -f interface/stlink.cfg \
    -c "adapter serial $TGT_SN" -c 'transport select swd' -f "$TGT_CFG" \
    -c 'reset_config srst_only srst_nogate connect_assert_srst' \
    -c 'adapter srst pulse_width 20' -c 'adapter srst delay 100' \
    -c 'adapter speed 1000' "$@"
}

# stm32flash on the observer (OBS) through its ROM bootloader, followed by the
# given arguments. OBS_GPIO holds the DTR/RTS sequences that enter and leave the
# bootloader. At 115200 baud the bootloader often measures the baud rate wrong.
obs_stm32flash() {
  stm32flash -b 57600 -i "$OBS_GPIO" "$@" "$OBS"
}

case ":$PATH:" in
  *":$ARM_TOOLCHAIN/bin:"*) ;;
  *) export PATH="$ARM_TOOLCHAIN/bin:$PATH" ;;
esac

cd "$LAB"
