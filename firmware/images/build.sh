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
  cmp "$OUT/$name/zephyr/zephyr.hex" "firmware/images/$name.hex" && echo "$name: same"
}

only=("$@")
ZEPHYR_BASE="$WS/zephyr-before" build zephyr-uart-tx before
build zephyr-uart-tx fixed
build zephyr-uart-tx fixed.p1 zephyr-uart-tx-1
build zephyr-uart-tx fixed.p12 zephyr-uart-tx-{1,2}
for adapter in zephyr-{spi,can-tx,counter,dma}; do build $adapter fixed; done
for adapter in hal-{can-tx,adc,dma,dma2d}; do build $adapter 1.13.5; done
for adapter in hal-{uart-tx,usart-tx,irda-tx,smartcard-tx,qspi-rx}; do
  build $adapter 1.13.5
  build $adapter 1.13.5.p1 $adapter-1
done
build hal-spi-tx 1.13.5
build hal-spi-tx 1.13.5.p1 hal-spi-tx-1
build hal-spi-tx 1.13.5.p12 hal-spi-tx-{1,2}
build hal-spi-txrx 1.13.5
build hal-spi-txrx 1.13.5.p1 hal-spi-tx-1
build hal-spi-txrx 1.13.5.p12 hal-spi-tx-{1,2}
build hal-spi-txrx 1.13.5.p123 hal-spi-tx-{1,2} hal-spi-txrx-1
build hal-i2c-rx 1.13.5
build hal-i2c-rx 1.13.5.p1 hal-i2c-rx-1
build hal-i2c-rx 1.13.5.p12 hal-i2c-rx-{1,2}
build hal-i2c-rx 1.13.5.p123 hal-i2c-rx-{1,2,3}
