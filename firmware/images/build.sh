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
steps zephyr-uart-tx fixed
steps zephyr-can-tx fixed zephyr-can-tx-1
for adapter in zephyr-{spi,counter,dma}; do steps $adapter fixed; done
for adapter in hal-{uart-tx,usart-tx,irda-tx,smartcard-tx,spi-tx,spi-txrx,can-tx,dma}; do steps $adapter 1.13.5; done
for adapter in hal-{adc,dma2d,i2c-rx,qspi-rx}; do steps $adapter 1.13.5; done      # no decoder: not run in the comparison
for adapter in chibios-{spi,uart-tx,can-tx}; do steps $adapter 21.11.5; done
for adapter in cmsis-{usart-tx,spi}; do steps $adapter 1.5.0; done
for adapter in rtthread-{uart-tx,timer}; do steps $adapter 5.3.0; done
steps nuttx-oneshot 13.1.1
build nuttx-timer 13.1.1
build nuttx-timer 13.1.1.p12 nuttx-timer-1 nuttx-timer-2
for adapter in riot-{can-tx,timer}; do steps $adapter 2026.10; done
for adapter in mbed-{uart-tx,spi,can-tx}; do steps $adapter 7.1.0; done
