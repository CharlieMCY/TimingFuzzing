#!/bin/bash
# Builds every image used for the results and compares it with the archived one
# (README Section 2.3): firmware/images/build.sh [<build>...]
set -euo pipefail
cd "$(dirname "$(realpath "$0")")/../.."

build() {   # <adapter> <version>
  local name="$1-$2"
  [ ${#only[@]} -eq 0 ] || [[ " ${only[*]} " == *" $name "* ]] || return 0
  firmware/target/build.sh "$1" "$2" > /dev/null
  local built="$OUT/$name/zephyr/zephyr.hex"
  [ -e "$built" ] || built="$OUT/$name/image.hex"   # the build of another framework
  cmp "$built" "firmware/images/$name.hex" && echo "$name: same"
}

only=("$@")
for adapter in zephyr-{uart-tx,can-tx,spi,counter,dma}; do build $adapter fixed; done
for adapter in hal-{uart-tx,usart-tx,irda-tx,smartcard-tx,spi-tx,spi-txrx,can-tx,dma}; do build $adapter 1.13.5; done
for adapter in hal-{adc,dma2d,i2c-rx,qspi-rx}; do build $adapter 1.13.5; done      # no decoder: not run in the comparison
for adapter in chibios-{spi,uart-tx,can-tx}; do build $adapter 21.11.5; done
for adapter in cmsis-{usart-tx,spi}; do build $adapter 1.5.0; done
for adapter in rtthread-{uart-tx,timer}; do build $adapter 5.3.0; done
for adapter in nuttx-{oneshot,timer}; do build $adapter 13.1.1; done
for adapter in riot-{can-tx,timer}; do build $adapter 2026.10; done
for adapter in mbed-{uart-tx,spi,can-tx}; do build $adapter 7.1.0; done
