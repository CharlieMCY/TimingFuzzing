#!/usr/bin/env bash
# Build the observer firmware for the chip of README Section 2.4 (CHIP, FAMILY,
# PART, DMA_RAM). Output: $OUT/$CHIP/observer.elf, observer.map, observer.bin.
set -euo pipefail
: "${WS:?source ./env.sh first}" "${OUT:?source ./env.sh first}"
: "${CHIP:?set the chip (README Section 2.4)}" "${FAMILY:?}" "${PART:?}" "${DMA_RAM:?}"

cd "$(dirname "${BASH_SOURCE[0]}")"
CMSIS="$WS/modules/hal/cmsis/CMSIS/Core/Include"
SOC="$WS/modules/hal/stm32/stm32cube/$FAMILY/soc"
DEST="$OUT/$CHIP"
mkdir -p "$DEST"

arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -mfloat-abi=soft \
  -g3 -O2 -Wall -Wextra -Werror -ffreestanding -fno-builtin -fno-stack-protector \
  -nostdlib -std=c11 -D"$PART" -isystem "$CMSIS" -isystem "$SOC" -I ../common \
  -Wl,--defsym=DMA_RAM="$DMA_RAM" -T link.ld \
  -Wl,-Map="$DEST/observer.map",--build-id=none \
  startup.S main.c board.c capture.c trace.c ../common/proto.c -lgcc -o "$DEST/observer.elf"
arm-none-eabi-objcopy -O binary "$DEST/observer.elf" "$DEST/observer.bin"
arm-none-eabi-size "$DEST/observer.elf"
