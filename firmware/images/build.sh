#!/bin/bash
# Builds every image used for the results and compares it with the archived one
# (README Section 2.3): firmware/images/build.sh [<build>...]
set -euo pipefail
cd "$(dirname "$(realpath "$0")")/../.."

build() {   # <adapter> <version> [<patch>...]
  local name="$1-$2" patches=()
  [ ${#only[@]} -eq 0 ] || [[ " ${only[*]} " == *" $name "* ]] || return 0
  for patch in "${@:3}"; do patches+=("patches/$patch.diff"); done
  firmware/target/build.sh "$1" "$2" "${patches[@]}" > /dev/null
  local built="$OUT/$name/zephyr/zephyr.hex"
  [ -e "$built" ] || built="$OUT/$name/image.hex"   # the build of another framework
  cmp "$built" "firmware/images/$name.hex" && echo "$name: same"
}

steps() {   # <adapter> <version> [<patch>...]: the released driver, then with its first patch, its first two, and so on
  local adapter=$1 version=$2 n
  shift 2
  build "$adapter" "$version"
  for ((n = 1; n <= $#; n++)); do
    build "$adapter" "$version.p$(seq -s '' "$n")" "${@:1:n}"
  done
}

only=("$@")
ZEPHYR_BASE="$WS/zephyr-before" build zephyr-uart-tx before
steps zephyr-uart-tx fixed zephyr-uart-tx-{1,2,3}
steps zephyr-can-tx fixed zephyr-can-tx-{1,2,3,4}
for adapter in zephyr-{spi,counter,dma}; do steps $adapter fixed; done
for adapter in hal-{uart-tx,usart-tx,irda-tx,qspi-rx}; do steps $adapter 1.13.5 $adapter-1; done
steps hal-smartcard-tx 1.13.5 hal-smartcard-tx-{1,2}
steps hal-spi-tx 1.13.5 hal-spi-tx-{1,2}
steps hal-spi-txrx 1.13.5 hal-spi-tx-{1,2} hal-spi-txrx-1
steps hal-can-tx 1.13.5 hal-can-tx-{1,2}
steps hal-i2c-rx 1.13.5 hal-i2c-rx-{1,2,3}
for adapter in hal-{adc,dma,dma2d}; do steps $adapter 1.13.5; done
for adapter in chibios-{spi,uart-tx,can-tx}; do steps $adapter 21.11.5; done
for adapter in cmsis-{usart-tx,spi}; do steps $adapter 1.5.0; done
steps rtthread-uart-tx 5.3.0
steps rtthread-timer 5.3.0 rtthread-timer-1
steps nuttx-oneshot 13.1.1 nuttx-oneshot-{1,2,3}
steps nuttx-timer 13.1.1 nuttx-timer-{1,2}
