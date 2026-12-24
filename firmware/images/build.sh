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

only=("$@")
for adapter in zephyr-{uart-tx,can-tx,spi,counter,dma}; do build $adapter head; done
for adapter in hal-{uart-tx,usart-tx,irda-tx,smartcard-tx,spi-tx,spi-txrx,can-tx,dma}; do build $adapter head; done
for adapter in chibios-{spi,uart-tx,can-tx}; do build $adapter head; done
for adapter in cmsis-{usart-tx,spi}; do build $adapter head; done
for adapter in rtthread-{uart-tx,timer}; do build $adapter head; done
for adapter in nuttx-{oneshot,timer}; do build $adapter head; done
for adapter in riot-{can-tx,timer}; do build $adapter head; done
for adapter in mbed-{uart-tx,spi,can-tx}; do build $adapter head; done
