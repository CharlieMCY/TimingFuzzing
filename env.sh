# Environment for every new terminal (README Section 2.3).
# Usage, from the repository root:  source ./env.sh

LAB="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export LAB
export WS="$LAB/.work/z1"
export OUT="$LAB/build"
export FIX=ccf07d45b531ec54cd2fb1eead901c480eecf062
export OLD=56446ffbe80d449628219d3ebe1b4f213ab100f4
export BOARD_ROOT="$LAB"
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

if [ -f "$LAB/configs/local.env" ]; then
  source "$LAB/configs/local.env"
fi

# OpenOCD on the target probe (TGT_SN, TGT_CFG), followed by the given
# arguments. It connects under reset: after power-on, a firmware that idles
# in WFI blocks a connection without reset.
tgt_ocd() {
  "$OCD" -s "$OPENOCD_SCRIPTS" -f interface/stlink.cfg \
    -c "adapter serial $TGT_SN" -c 'transport select hla_swd' -f "$TGT_CFG" \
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
  *":$ZEPHYR_SDK_INSTALL_DIR/arm-zephyr-eabi/bin:"*) ;;
  *) export PATH="$ZEPHYR_SDK_INSTALL_DIR/arm-zephyr-eabi/bin:$PATH" ;;
esac

cd "$LAB"
