#!/bin/bash
# Downloads the sources of the drivers under test into $WS, each at one commit, and
# checks that no file differs from it (README Section 2.1): firmware/sources.sh
# The commits are the heads of the repositories on 2026-12-24 at 05:14 UTC (the two
# CMSIS repositories at 05:30 UTC), and what these heads name for their parts.
set -euo pipefail

get() {   # <folder> <GitHub repository> <commit>
  local folder="$WS/$1"
  if [ "$(git -C "$folder" rev-parse -q --verify HEAD 2>/dev/null)" != "$3" ]; then
    git init -q "$folder"
    git -C "$folder" fetch -q --depth 1 "https://github.com/$2.git" "$3"
    git -C "$folder" checkout -q --detach "$3"
  fi
  if [ -n "$(git -C "$folder" status --porcelain)" ]; then
    echo "$1: changed, see: git -C $folder status" >&2
    exit 1
  fi
  echo "$1: ${3:0:8}, unmodified"
}

get zephyr                  zephyrproject-rtos/zephyr               5a8ad247450360f2059e88e2d2542eac74b53c87
get modules/hal/stm32       zephyrproject-rtos/hal_stm32            33c37c1c6e7c69ab953c1ad9de764b84c27846a2
get modules/hal/cmsis       zephyrproject-rtos/cmsis                512cc7e895e8491696b61f7ba8066b4a182569b8
get modules/hal/cmsis_6     zephyrproject-rtos/CMSIS_6              1c1840af7a7e757d6e2fec3ddb0e5ce0dfcc93c8
get modules/lib/picolibc    zephyrproject-rtos/picolibc             01254932e8e81085817ed61fd858648584ffe37c
get st/stm32l4xx-hal-driver STMicroelectronics/stm32l4xx-hal-driver a369bff07f72ffa7cc06e7ae53f5a1c6519d11de
get st/cmsis-device-l4      STMicroelectronics/cmsis-device-l4      ca0bfa2b8b68dc2994b27fba0a10dfd28d086ee1
get chibios                 ChibiOS/ChibiOS                         fd2e59c34878b1ef93ef5358f11fb5cc830027ff
get cmsis/driver-stm32      Open-CMSIS-Pack/CMSIS-Driver_STM32      bf8563054bb169d9c028ad5d8b9259c0056003d4
get cmsis/cmsis-6           ARM-software/CMSIS_6                    840f74e17d601d0e3836faf2f054accddcd9c855
get rtthread                               RT-Thread/rt-thread                      2b9d73da3cd85b2ba1cd50e116bfd4a8c5542595
get rtthread-index                         RT-Thread/packages                       f62847128c434b45b7b201791f0b91a849625386
get rtthread-packages/stm32l4_hal_driver   RT-Thread-packages/stm32l4_hal_driver    e9518a30bb3f0743e7f677dbd4bdf13b0635145c
get rtthread-packages/stm32l4_cmsis_driver RT-Thread-packages/stm32l4_cmsis_driver  90bdfb667eb879813ee367596a9d6e6433ce6c1d
get rtthread-packages/CMSIS-Core           RT-Thread-packages/CMSIS-Core            39d8e01f0be84b83a8f11d33756e82ce1ef07a84
get nuttx                   apache/nuttx                            cd551311738d66e12082efa8053dac5788c3d63e
get nuttx-apps              apache/nuttx-apps                       4a84de34013abf923406d01856cde6aad9934182
get riot                        RIOT-OS/RIOT                        f295aa797db6c3155b0b90da12eeeb8dcfb1dc4b
get riot-packages/stm32cmsis/l4 STMicroelectronics/cmsis-device-l4  013bf0e41256ffbc2b539676f2007d08b297a86a
get riot-packages/cmsis         ARM-software/CMSIS_5                2b7495b8535bdcb306dac29b9ded4cfb679d7e5c
get mbed                             mbed-ce/mbed-os        c0a189871ca60d257c8a5c5c1ecbfd519df0fd3b
get mbed/cmsis/CMSIS_6               ARM-software/CMSIS_6   6f0a58d01aa9bd2feba212097f9afe7acd991d52
get mbed/cmsis/CMSIS-RTX             ARM-software/CMSIS-RTX ad98f97df50191d765ec8456b66784bd30bcab7e
get mbed/features/frameworks/rtt/RTT SEGGERMicro/RTT        4d8feab3150f86f37a9d323ddc88d6cdf5673072
