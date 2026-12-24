#!/bin/bash
# Downloads the sources of the drivers under test into $WS, each at one commit, and
# checks that no file differs from it (README Section 2.1): firmware/sources.sh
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

get zephyr                  zephyrproject-rtos/zephyr               ccf07d45b531ec54cd2fb1eead901c480eecf062
get zephyr-before           zephyrproject-rtos/zephyr               56446ffbe80d449628219d3ebe1b4f213ab100f4
get modules/hal/stm32       zephyrproject-rtos/hal_stm32            6e4716f8ac2c6e6159a958a836e1dcca06804456
get modules/hal/cmsis       zephyrproject-rtos/cmsis                d1b8b20b6278615b00e136374540eb1c00dcabe7
get st/stm32l4xx-hal-driver STMicroelectronics/stm32l4xx-hal-driver 047a8610c7dc0dcfdb4cd63b86cd3a2cbd3e5899
get st/cmsis-device-l4      STMicroelectronics/cmsis-device-l4      dc04e41afbd7c204cd09f2fa5dd29658efbaff6c
get chibios                 ChibiOS/ChibiOS                         f4bbadf964fc746aef8bbcf34135c7d8fabb8eae
get cmsis/driver-stm32      Open-CMSIS-Pack/CMSIS-Driver_STM32      763ce5d06d08193edc75178f7bb2442ad58f5868
get cmsis/cmsis-6           ARM-software/CMSIS_6                    af1b110e46a1720349f6f125e386e126767699bd
get rtthread                               RT-Thread/rt-thread                      99428a1e7f7447955aa860f7c969273a12095b8f
get rtthread-index                         RT-Thread/packages                       f62847128c434b45b7b201791f0b91a849625386
get rtthread-packages/stm32l4_hal_driver   RT-Thread-packages/stm32l4_hal_driver    e9518a30bb3f0743e7f677dbd4bdf13b0635145c
get rtthread-packages/stm32l4_cmsis_driver RT-Thread-packages/stm32l4_cmsis_driver  90bdfb667eb879813ee367596a9d6e6433ce6c1d
get rtthread-packages/CMSIS-Core           RT-Thread-packages/CMSIS-Core            39d8e01f0be84b83a8f11d33756e82ce1ef07a84
get nuttx                   apache/nuttx                            4268617f28ad0ed7e900a081ea1b33c9347458b3
get nuttx-apps              apache/nuttx-apps                       3c772ea35b9245972e18999828f7b533e6fc57cc
get nuttx-master            apache/nuttx                            cd551311738d66e12082efa8053dac5788c3d63e
get nuttx-apps-master       apache/nuttx-apps                       4a84de34013abf923406d01856cde6aad9934182
get riot                        RIOT-OS/RIOT                        78acd33c53c0148496dfc0112c00404f838c4ef7
get riot-packages/stm32cmsis/l4 STMicroelectronics/cmsis-device-l4  013bf0e41256ffbc2b539676f2007d08b297a86a
get riot-packages/cmsis         ARM-software/CMSIS_5                2b7495b8535bdcb306dac29b9ded4cfb679d7e5c
get mbed                             mbed-ce/mbed-os        a4c70564a53408e748c7bd77c7fc08af2b7297dd
get mbed/cmsis/CMSIS_6               ARM-software/CMSIS_6   6f0a58d01aa9bd2feba212097f9afe7acd991d52
get mbed/cmsis/CMSIS-RTX             ARM-software/CMSIS-RTX ad98f97df50191d765ec8456b66784bd30bcab7e
get mbed/features/frameworks/rtt/RTT SEGGERMicro/RTT        4d8feab3150f86f37a9d323ddc88d6cdf5673072
