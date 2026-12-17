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
