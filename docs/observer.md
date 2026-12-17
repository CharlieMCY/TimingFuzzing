# Observer Board

A second board that watches the signals of the target board: the output of the driver under test, and a marker that is high during each call. No result needs it. The checks here show that both boards and the wires work.

Install the host first (README Section 1).

| Part | Used here |
|---|---|
| Board | Alientek Apollo, STM32F767 ([documentation](https://www.openedv.com/docs/boards/stm32/zdyz_stm32f767_apollo.html)) or STM32H743 ([documentation](https://www.openedv.com/docs/boards/stm32/zdyz_stm32h743_apollo.html)) |
| Cable | USB data cable from the host to the USB-to-serial connector of the board |
| Jumper wires | Three, 10 to 15 cm |

## Wiring

Power off both boards.

| Signal | Pandora | Apollo |
|---|---|---|
| USART3 TX, output under test | J3-2, PB10 | PC6 |
| Marker | J3-3, PB12 | PC7 |
| Ground | J3-10, GND | GND |

- **Pandora J3** runs along the top edge. In its inner row, pin 1 is the square pad at the right end. Counting to the left: PC4, PB10, PB12, PB14. Pin 10, at the left end, is GND. Leave pin 11 (3V3) unconnected.
- **Apollo** pins are labelled PC6 and PC7. On older F767 base boards use connector P7: `DCMI_D0` is PC6 and `DCMI_D1` is PC7. On the H743, find PC6 and PC7 in the base-board schematic. Remove any expansion module that uses these pins.
- **Apollo serial jumpers** connect the USB-to-serial bridge to USART1: RXD to PA9, TXD to PA10. Keep BOOT0 at the normal-boot position.

Power both boards on. If Ubuntu runs in a virtual machine, attach the `USB Serial` device to it.

## Identify the board

The host flashes and resets the observer over its serial port, through the ROM bootloader:

```bash
sudo apt install --yes stm32flash
lsusb -d 1a86:7523                               # one line: CH340 serial converter
```

Save the port and the chip. F767:

```bash
cat >> configs/local.env <<'EOF'
export OBS=/dev/serial/by-id/usb-1a86_USB_Serial-if00-port0 OBS_GPIO='-dtr&rts,dtr,:-dtr&rts,-rts'
export CHIP=f767 FAMILY=stm32f7xx PART=STM32F767xx DMA_RAM=0x20020000
EOF
source ./env.sh
obs_stm32flash                                   # Device ID    : 0x0451 (STM32F76xxx/77xxx)
```

For the H743 the second line is `export CHIP=h743 FAMILY=stm32h7xx PART=STM32H743xx DMA_RAM=0x30000000`, and the device ID is `0x0450`.

To keep the factory firmware, 1 MB on the F767 and 2 MB (`2097152`) on the H743, and to write it back later. If the read stops with an error, run it again:

```bash
mkdir -p runs/apollo
obs_stm32flash -r runs/apollo/factory-flash.bin -S 0x08000000:1048576
obs_stm32flash -w runs/apollo/factory-flash.bin -v
```

## Firmware

```bash
firmware/observer/build.sh
sha256sum -c configs/observer.sha256             # build/f767/observer.bin: OK
obs_stm32flash -w "$OUT/$CHIP/observer.bin" -v   # ... (100.00%) Done.
```

If flashing stops with an error, run it again. The requests of the observer are in [protocol.md](protocol.md).

## Wiring check

The target runs the GPIO shell of Zephyr for this check:

```bash
cmake -G Ninja -S "$WS/zephyr/samples/subsys/shell/shell_module" -B "$OUT/shell" -DBOARD=pandora_stm32l496 \
  -DBOARD_ROOT="$BOARD_ROOT" -DZephyr_DIR="$WS/zephyr/share/zephyr-package/cmake" \
  -DZEPHYR_MODULES="$WS/modules/hal/cmsis;$WS/modules/hal/stm32" -DCONFIG_GPIO_SHELL=y -DCONFIG_DEBUG_INFO=y
cmake --build "$OUT/shell" -j 4
sha256sum -c configs/firmware.sha256             # build/shell/zephyr/zephyr.bin: OK
tgt_ocd -c "program {$OUT/shell/zephyr/zephyr.elf} verify reset exit"
python -m host.wirecheck
```

```text
observer: O 1 f767 4000000
step  target                 target 10 12   observer PINS  expected  result
1     10 and 12 output low   0 0            P 0 0          0 0       OK
2     10 high                1 0            P 1 0          1 0       OK
3     12 high                1 1            P 1 1          1 1       OK
4     10 low                 0 1            P 0 1          0 1       OK
5     12 low                 0 0            P 0 0          0 0       OK
6     10 and 12 input        1 0            P 1 0          1 0       OK
wiring OK
```

A failed check prints a hint: swapped wires, touching wires, or a channel that never changes.

## Tests with both boards

```bash
BENCH_HW=1 python -m pytest -q tests             # no failures
```

The tests flash both boards and leave `zephyr-uart-tx-fixed` on the target.
