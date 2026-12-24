# Observer Board

The observer board records what the hardware of the target really does. It captures every edge of the lines of the driver under test, and of a marker that changes its level at the entry and at the return of each call. The method uses this capture twice ([method.md](method.md)):

| Use | What the capture gives |
|---|---|
| Oracle | Evidence of the hardware state that does not come from the software under test |
| Fuzzing | The moments at which the hardware state really changes |

The wiring and the installation are in README Sections 1.2 and 1.6, the requests in [protocol.md](protocol.md).

## Signals

| Observer input | Signal | On the Pandora |
|---|---|---|
| Channel 1, PC6, TIM3_CH1 | Output of the driver under test | PB10: USART3 TX, SPI2 clock, TIM2 output, or a pin that a DMA transfer writes |
| Channel 2, PC7, TIM3_CH2 | Marker | PB12 |
| Channel 3, PC8, TIM3_CH3 | Second line of the output | PB15: SPI2 data |
| Channel 4, PC9, TIM3_CH4 | Output of the driver under test | PB9: CAN1 transmit |

A round captures the marker and the lines of its driver. `ARM` names them, each with the level at which its line rests; the other inputs are neither captured nor pulled.

### Resting levels

A driver does not drive its line all the time: an open-drain line is high by a pull-up only, and some drivers switch their device off between two transfers. Such a line has to keep a firm level, or an edge on the wire next to it shows on it as an edge of its own. Three rules follow:

| Rule | Reason |
|---|---|
| The observer pulls each captured input to the resting level of its line | It holds the line while nothing drives it |
| The adapter gives a pin that the driver can let go a pull to the same level | Two pulls against each other leave the line between the levels. Then every edge of the marker tips it |
| A line on channel 3 or 4 rests high | The Apollo board pulls PC8 and PC9 up by itself: they are also data lines of its card slot |

The resting level of each line of a signal is in `REST` of [host/wire.py](../host/wire.py): high for `uart` and `can`, low for `irda`, `during`, `halves` and the clock of `spi`. The data line of `spi` has no level of its own while the device is off; it is on channel 3 and so rests high.

## Capture

| Part | Value |
|---|---|
| Timer | TIM3 counts at 16 MHz: one tick is 62.5 ns, 5 CPU cycles of the target. On the F767 the clock comes from the 25 MHz crystal of the board |
| Edges | Each captured channel latches the counter at every rising and falling edge, without a filter. DMA stores the latched value, so no edge waits for the CPU |
| Edges close together | DMA takes some bus cycles for each value, and an edge that comes before the last one is stored is lost. The F767 therefore runs at 192 MHz, the DMA with it; the timers sit on APB1, at 48 MHz. When edges of several channels come together, the marker is stored first: a short call or a short pause between two calls puts its edges closer together than those of a signal. What the capture stores is measured in [bench.md](bench.md#values-taken-from-measurements) |
| Second line | Channel 3 is captured with its rising edges on timer channel 3 and its falling edges on timer channel 4, whenever channel 4 is not captured itself. Each edge of a short pulse then has its own place, and a pulse shorter than the storing time loses no edge. The firmware puts the two rows back into one; an edge that does not change the level is left out |
| Long times | The counter has 16 bits and wraps every 4.096 ms. An interrupt at each half period notes how many edges are stored: TIM3 gives it at its overflow, and TIM4, which runs half a period apart, in the middle. From these notes the firmware rebuilds the full time of each edge. The times are right if no note comes more than a quarter period, 1 ms, late. A note half a period late sets the flag `8`; one between a quarter and a half period late sets none |
| Size | 16384 edges for each timer channel, 8 s for a capture |
| Faults | A full buffer, an edge that came before the one before it was stored, a DMA error, a note half a period late, a capture longer than 8 s: each sets a flag of the channel ([protocol.md](protocol.md#d-line)), and the host does not use such a capture |

`firmware/observer/capture.c` holds the timer and the DMA, `trace.c` the rebuilding of the times and the number text. `trace.c` has no register access, and `tests/test_firmware_trace.py` runs it on the host.

## From the capture to data units

[host/wire.py](../host/wire.py) reads the capture of a round in four steps:

| Step | Part of `host/wire.py` | Result |
|---|---|---|
| Edges | `edges` | Level at the start and tick of each edge, for each channel. A flag or a number of edges that does not fit the levels makes the capture unusable |
| Time | `Clock` | CPU cycles of the target for each tick, interpolated between the marker edges, whose times the target has noted. The capture is unusable if the marker does not show two edges for each call, or if the time between two edges and between their notes differs by more than 20 cycles and 0.1 %, or if the marker does not start low |
| Margin | `Clock.margin` | What a time can be off by: 15 cycles at a marker edge, and 0.1 % of the distance to the nearest marker edge more, because the oscillators of the two boards wander against each other |
| Data units | `DECODERS` | The decoder named by the `signal` entry of the driver in `configs/bench.json` turns the edges of the output into data units. It adds to the margin what its own computation can be off by: for the end of a UART frame half a cycle for each bit, 5 cycles for a frame of 10 bits. A unit whose end is an edge of the line, and not computed from its begin, takes the larger margin of its two ends |

| `code` | Lines | A data unit |
|---|---|---|
| `uart` | One | A frame of `frame` bits: start bit, `bits` bits with the lowest first, stop bit. It begins at the falling edge of the start bit. A line that is back at 1 in the middle of the start bit shows a broken unit, and the next edge can begin a frame, as for a receiver. With `parity`, the bits hold an even number of ones: a smartcard frame has 9 such bits and takes 11.5 bit times |
| `irda` | One | The same frame as pulses: a bit that is 0 is a pulse of 3/16 of the bit time, which begins `lead` bit times into the bit. The USART of the STM32L4 gives it after 1/16 |
| `spi` | Clock and data | Eight clock pulses in a row; the data is taken at each rising edge, the highest bit first |
| `can` | One | One data byte of a frame. The units of a frame cover it from its first bit to the end of frame; stuffed bits are left out, and the check sum is verified |
| `during` | One | A time in which the line is high: the device has a request to work on |
| `laps` | One | The same reading, for a timer whose counter goes round and whose line is high while the counter is not 0: the line falls for one clock when the driver sets the counter back after it has started it, and again when the time has run out; then the counter counts on until the driver switches it off. A request so has up to three highs |
| `halves` | One | A pulse and the pause after it, `unit` clocks in all: the line is set at the begin of each data unit and cleared in its middle. The falling edge counts the unit, so a unit shows also when the line was left high before it |

The units of the first four carry the data of the request and so name it. The units of `during`, `laps` and `halves` carry none, so their time tells whose they are (`put` in [host/rounds.py](../host/rounds.py)):

| `code` | A unit is | It belongs to |
|---|---|---|
| `halves` | One data unit | The oldest accepted request that still lacks a unit, and that no stop has ended before |
| `during` | All the time in which the device works on a request | The last request accepted before it. It stands for as many data units as this time has room for, by the shortest duration of the contract, counted from the entry of the call |
| `laps` | One of up to three highs of a request | The last request accepted before it. Of the highs of one request the second is all the time in which the device works on it, or the only one; it is read as a unit of `during`, and the others are left out |

Another kind of output is one more decoder in `DECODERS`, with the resting levels of its lines in `REST`, its form in `FORMS` if its units carry no data, and a `signal` entry that names it.

## Wiring check

The check drives the four wired pins of the target low, then each of them high alone, then all high, and reads the levels on the observer. The target runs the GPIO shell of Zephyr for it:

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
observer: O 2 f767 16000000 4
step  target           target 10 12 15 9    observer PINS   expected     result
1     all output low   0 0 0 0              P 0 0 0 0       0 0 0 0      OK
2     10 high          1 0 0 0              P 1 0 0 0       1 0 0 0      OK
3     12 high          0 1 0 0              P 0 1 0 0       0 1 0 0      OK
4     15 high          0 0 1 0              P 0 0 1 0       0 0 1 0      OK
5     9 high           0 0 0 1              P 0 0 0 1       0 0 0 1      OK
6     all output high  1 1 1 1              P 1 1 1 1       1 1 1 1      OK
wiring OK
```

A failed check prints a hint: a wire in another hole, wires that touch, or a channel that never changes.

## Factory firmware

To keep the factory firmware of the observer, 1 MB on the F767 and 2 MB (`2097152`) on the H743, and to write it back later. If the read stops with an error, run it again:

```bash
mkdir -p runs/apollo
obs_stm32flash -r runs/apollo/factory-flash.bin -S 0x08000000:1048576
obs_stm32flash -w runs/apollo/factory-flash.bin -v
```
