# STM32 Timing Fuzzing Bench

A two-board bench for timing fuzzing of STM32 firmware. The target board runs the firmware under test and issues API calls at chosen moments. The observer board timestamps the target's signals with timer input capture. The host plans the test cases, flashes the firmware versions to compare, and collects the results.

| Part | Role | Hardware used here |
|---|---|---|
| Host | Plans test cases, flashes firmware, collects results | Ubuntu 22.04.5 LTS, ARM64 |
| Target board | Runs the firmware under test | Alientek Pandora STM32L496VET6 |
| Observer board | Timestamps target signals | Alientek Apollo STM32F767 or STM32H743 |

The repository includes one example: [Zephyr STM32 UART driver](#example-zephyr-stm32-uart-driver).

Open every terminal in the repository root. The serial protocol of the boards is in [docs/protocol.md](docs/protocol.md). Measured results are in [docs/bench.md](docs/bench.md).

## 1. Hardware

### 1.1 Parts

| Part | Connects |
|---|---|
| USB data cable | Host to the target board's on-board debugger and serial port (Pandora: `ST_LINK` connector, next to the ON/OFF switch) |
| USB data cable | Host to the observer board's USB-to-serial connector, also used to flash the observer |
| Jumper wires, 10 to 15 cm | Target signals to observer inputs, and ground to ground |

### 1.2 Target board serial jumpers (Pandora)

1. Power off Pandora and turn it with the two USB connectors pointing right.
2. Find the 2×2 header labelled TXD and RXD. Pin 1 is the square pad at the bottom right.
3. Fit the two jumpers horizontally:

| Jumper | Connects |
|---|---|
| Top row, pin 3 to pin 2 | `UART1_RX` (PA10) to `STLINK_TX` |
| Bottom row, pin 4 to pin 1 | `UART1_TX` (PA9) to `STLINK_RX` |

Leave the `USB_OTG` connector unused. Boot from internal Flash.

### 1.3 Signal connections

Power off both boards. Connect each target signal to an observer capture input, and connect the grounds. If both Apollo boards are available, use the F767.

| Observer input | Apollo F767 | Apollo H743 |
|---|---|---|
| Capture channel 1 (TIM3 CH1) | PC6 | PC6 |
| Capture channel 2 (TIM3 CH2) | PC7 | PC7 |
| Ground | GND | GND |

Wiring for the [Zephyr STM32 UART driver](#example-zephyr-stm32-uart-driver) example:

| Observer input | Pandora | Target signal |
|---|---|---|
| Capture channel 1 | J3-2, PB10 | USART3 TX |
| Capture channel 2 | J3-3, PB12 | Marker GPIO |
| Ground | J3-10, GND | Ground |

- **Pandora J3** runs along the top edge. In its inner row, pin 1 is the square pad at the right end. Counting to the left: PC4, PB10, PB12, PB14. Pin 10, at the left end, is GND. Leave pin 11 (3V3) unconnected.
- **Apollo** pins are labelled PC6 and PC7. On older F767 base boards use connector P7: `DCMI_D0` is PC6 and `DCMI_D1` is PC7. On the H743, find PC6 and PC7 in the base-board schematic. Remove any expansion module that uses these pins.
- **Apollo serial jumpers** connect the USB-to-serial bridge to USART1: RXD to PA9, TXD to PA10. Keep BOOT0 at the normal-boot position. The bridge's DTR and RTS lines drive reset and BOOT0, so the host resets and flashes the observer over this cable (Section 5).

### 1.4 Schematics

- Pandora: [documentation](https://www.openedv.com/docs/boards/iot/zdyz_panduola.html)
- Apollo F767: [documentation](https://www.openedv.com/docs/boards/stm32/zdyz_stm32f767_apollo.html)
- Apollo H743: [documentation](https://www.openedv.com/docs/boards/stm32/zdyz_stm32h743_apollo.html), [V2 documentation](https://www.openedv.com/docs/boards/stm32/zdyz_stm32h743_apolloV2.html)

## 2. Ubuntu setup

### 2.1 Install tools (once)

1. Check the system:

```bash
grep PRETTY_NAME /etc/os-release   # Ubuntu 22.04.5 LTS
uname -m                           # aarch64
python3 --version                  # Python 3.10.x
df -h "$HOME"                      # 8 GB or more available
```

2. Check that the arm64 `jammy-updates` source is enabled:

```bash
grep -rhE '^deb .*ubuntu-ports/? +jammy-updates' /etc/apt/sources.list /etc/apt/sources.list.d/
```

If nothing is printed, add it:

```bash
echo 'deb [arch=arm64] http://ports.ubuntu.com/ubuntu-ports/ jammy-updates main restricted universe multiverse' \
  | sudo tee /etc/apt/sources.list.d/ports-jammy-updates.list
```

3. Install the packages:

```bash
sudo apt update
sudo apt install --yes git curl wget ca-certificates xz-utils file nano \
  build-essential cmake ninja-build gperf ccache device-tree-compiler \
  python3-dev python3-pip python3-venv python3-setuptools python3-wheel \
  libmagic1 libusb-1.0-0 libtinfo6 libncursesw6 usbutils udev telnet unzip psmisc stm32flash
cmake --version                    # cmake version 3.22.1
dpkg-query -W stm32flash           # stm32flash 0.5+git20200914+2b0f078-1
```

4. Add your user to the serial-port and debug-probe groups:

```bash
sudo usermod -aG dialout,plugdev "$USER"
```

5. Keep ModemManager off the bench serial ports:

```bash
sudo install -m 0644 configs/90-bench-serial.rules /etc/udev/rules.d/90-bench-serial.rules
sudo udevadm control --reload-rules
```

6. Log out of the Ubuntu session, log back in, and check:

```bash
id -nG                             # includes dialout and plugdev
```

### 2.2 Python environment (once)

```bash
mkdir -p .work/downloads .work/z1 build runs
python3 -m venv .venv
source .venv/bin/activate
python -m pip install --upgrade pip
python -m pip install 'west==1.5.0'
west --version                     # West version: v1.5.0
```

### 2.3 Every new terminal

```bash
source ./env.sh
```

`env.sh` activates `.venv`, puts the ARM toolchain on `PATH`, changes to the repository root, and sets the variables used below: `LAB` (repository root), `WS`, `OUT`, `BOARD_ROOT`, `ZEPHYR_SDK_INSTALL_DIR`, `SDKHOST`, `OCD`, `OPENOCD_SCRIPTS`, and the two Zephyr commits of the example, `FIX` and `OLD`. It also defines `tgt_ocd`, which runs OpenOCD on the target probe (`TGT_SN` and `TGT_CFG`, Section 4.1) and connects under reset, and `obs_stm32flash`, which runs `stm32flash` on the observer's ROM bootloader (`OBS` and `OBS_GPIO`, Section 5.1).

## 3. Zephyr and toolchain (once)

### 3.1 Download Zephyr

1. Fetch each Zephyr version under test into its own tree. For the example, fetch `$FIX` and add `$OLD` as a second worktree:

```bash
cd "$WS"
git init zephyr
git -C zephyr remote add origin https://github.com/zephyrproject-rtos/zephyr.git
git -C zephyr fetch --depth=2 origin "$FIX"
git -C zephyr checkout --detach "$FIX"
git -C zephyr worktree add --detach "$WS/zephyr-before" "$OLD"
git -C zephyr diff --name-only "$OLD" "$FIX"   # drivers/serial/uart_stm32.c
cat zephyr/SDK_VERSION                         # 0.17.0
```

2. Fetch the modules and the Python requirements:

```bash
cd "$WS"
west init -l zephyr
west update --narrow -o=--depth=1 cmsis cmsis_6 hal_stm32
python -m pip install -r "$LAB/configs/python-versions.txt"
python -m pip check                            # No broken requirements found.
west list -f '{name} {revision}' cmsis cmsis_6 hal_stm32
west boards --board-root "$LAB" | grep pandora_stm32l496   # pandora_stm32l496
```

The revisions must start with `cmsis d1b8b20b`, `cmsis_6 783317a3` and `hal_stm32 6e4716f8`.

### 3.2 Install the Zephyr SDK 0.17.0

1. Download and verify:

```bash
cd "$LAB/.work/downloads"
SDK_URL=https://github.com/zephyrproject-rtos/sdk-ng/releases/download/v0.17.0
BASE_PKG="zephyr-sdk-0.17.0_linux-$(uname -m)_minimal.tar.xz"
ARM_PKG="toolchain_linux-$(uname -m)_arm-zephyr-eabi.tar.xz"
curl -fL --retry 3 -o sha256.sum "$SDK_URL/sha256.sum"
curl -fL --retry 3 -o "$BASE_PKG" "$SDK_URL/$BASE_PKG"
curl -fL --retry 3 -o "$ARM_PKG" "$SDK_URL/$ARM_PKG"
grep -F "  $BASE_PKG" sha256.sum | sha256sum -c -   # OK
grep -F "  $ARM_PKG" sha256.sum | sha256sum -c -    # OK
```

2. Extract and install the host tools:

```bash
tar -xJf "$BASE_PKG" -C "$LAB/.work"
tar -xJf "$ARM_PKG" -C "$ZEPHYR_SDK_INSTALL_DIR"
cd "$ZEPHYR_SDK_INSTALL_DIR"
./setup.sh -h
cd "$LAB"
```

3. Check the tools:

```bash
arm-zephyr-eabi-gcc --version | head -n 1    # arm-zephyr-eabi-gcc (Zephyr SDK 0.17.0) 12.2.0
arm-zephyr-eabi-gdb --version | head -n 1    # GNU gdb (Zephyr SDK 0.17.0) 12.1
"$OCD" --version                             # Open On-Chip Debugger 0.11.0+dev-00728-gb6f95a16c
ls "$OPENOCD_SCRIPTS"/target/stm32{l4x,f7x,h7x}.cfg
```

4. Install the ST-LINK udev rules, then unplug and replug any connected probe:

```bash
sudo install -m 0644 "$SDKHOST/share/openocd/contrib/60-openocd.rules" /etc/udev/rules.d/60-openocd.rules
sudo udevadm control --reload-rules
```

### 3.3 Build two upstream samples

The target board definition is `boards/alientek/pandora_stm32l496`. West finds it through `BOARD_ROOT`, which `env.sh` sets.

1. Build Hello World and the GPIO shell:

```bash
cd "$WS"
west build --build-opt=-j4 -b pandora_stm32l496 -d "$OUT/hello" \
  zephyr/samples/hello_world -- \
  -DCONFIG_DEBUG_INFO=y -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
west build --build-opt=-j4 -b pandora_stm32l496 -d "$OUT/shell" \
  zephyr/samples/subsys/shell/shell_module -- \
  -DCONFIG_GPIO_SHELL=y -DCONFIG_DEBUG_INFO=y -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cd "$LAB"
```

If the build runs out of memory, use `--build-opt=-j1`.

2. Check the output:

```bash
arm-zephyr-eabi-size "$OUT/hello/zephyr/zephyr.elf" "$OUT/shell/zephyr/zephyr.elf"
grep -E '^CONFIG_(GPIO_SHELL|SHELL_BACKEND_SERIAL)=y' "$OUT/shell/zephyr/.config"
grep -E 'gpiob:' "$OUT/shell/zephyr/zephyr.dts"   # gpiob: gpio@48000400 {
sha256sum -c configs/firmware.sha256
```

Both ELF files must show a non-zero `text` size, both options must be `y`, and both images must report `OK`.

### 3.4 Host tests

```bash
python -m pytest -q tests                  # 83 passed, 49 skipped
```

The skipped tests use the boards (Sections 4.2.3, 4.4, 5.3 and 6.2).

## 4. Target board

### 4.1 Connect and identify

1. Power off the target board, check its serial jumpers (Section 1.2), connect its debugger USB connector to the host, and power it on. If Ubuntu runs in a virtual machine, attach the whole `STM32 STLink` USB device to it.

2. Check that the probe and its serial port appear:

```bash
lsusb | grep -i 0483               # 0483:374b STMicroelectronics ST-LINK/V2.1
ls -l /dev/serial/by-id/           # usb-STMicroelectronics_STM32_STLink_<serial>-if02 -> ../../ttyACM0
```

3. Run this line on its own and paste the full `/dev/serial/by-id/...` path of the target:

```bash
read -r -p 'Target serial port > ' TGT
```

4. Set the probe serial number and the OpenOCD target configuration, and check access:

```bash
export TGT
export TGT_SN="$(udevadm info --query=property --name="$TGT" | sed -n 's/^ID_SERIAL_SHORT=//p')"
export TGT_CFG=target/stm32l4x.cfg
lsusb -v -d 0483: 2>/dev/null | grep iSerial   # same value as $TGT_SN
stty -F "$TGT" -a | head -n 1                  # no "Permission denied"
fuser -v "$TGT"                                # no output: the port is free
udevadm info --query=property --name="$TGT" | grep MM_DEVICE_IGNORE   # ID_MM_DEVICE_IGNORE=1
```

5. Save the three values; `env.sh` loads them in every new terminal:

```bash
printf 'export TGT=%q\nexport TGT_SN=%q\nexport TGT_CFG=%q\n' "$TGT" "$TGT_SN" "$TGT_CFG" > configs/local.env
```

### 4.2 Chip ID, backup and reset

1. Read the chip ID:

```bash
tgt_ocd -c init -c 'reset halt' -c 'mdw 0xE0042000' -c 'flash probe 0' -c 'reset run' -c shutdown
```

The value at `0xe0042000` ends in `461` (STM32L496). `flash probe` reports `STM32L49/L4Axx` with 512 KB of Flash.

2. Back up the factory firmware:

```bash
mkdir -p "$LAB/runs/pandora"
tgt_ocd -c init -c 'reset halt' \
  -c "dump_image {$LAB/runs/pandora/factory-flash.bin} 0x08000000 0x80000" -c 'reset run' -c shutdown
sha256sum "$LAB/runs/pandora/factory-flash.bin"
```

To restore the backup:

```bash
tgt_ocd -c "program {$LAB/runs/pandora/factory-flash.bin} 0x08000000 verify reset exit"
```

3. **Target reset command.** Resets the target through the NRST line of its on-board probe, the same as pressing RESET:

```bash
tgt_ocd -c init -c 'reset run' -c shutdown
```

4. **Target serial terminal.** Open it in a second terminal before running the reset command. Exit with Ctrl+].

```bash
source ./env.sh
python -m serial.tools.miniterm "$TGT" 115200 --eol CR
```

#### 4.2.1 Automated test with Twister

Close every serial terminal and OpenOCD session on the target first.

1. Check the test case, and check that the serial port and the probe are free:

```bash
cd "$WS/zephyr"
export ZEPHYR_BASE="$WS/zephyr"
grep -A1 regex samples/hello_world/sample.yaml   # - "Hello World! (.*)"
fuser -v "$TGT"                                  # no output
pgrep -a openocd                                 # no output
```

2. Plan the run. Nothing is flashed:

```bash
export SMOKE="$LAB/runs/pandora/$(date +%Y%m%d-%H%M%S)"
mkdir -p "$SMOKE"
python scripts/twister -T samples/hello_world -p pandora_stm32l496/stm32l496xx \
  --board-root "$LAB/boards" \
  --device-testing --device-serial "$TGT" --device-serial-baud 115200 \
  --west-runner openocd --west-flash="--cmd-pre-init=adapter serial $TGT_SN" \
  -j 1 --dry-run -O "$SMOKE/plan"
grep -E '"(name|runnable)"' "$SMOKE/plan/testplan.json"
```

Expected:

```text
"name":"samples/hello_world/sample.basic.helloworld",
"runnable":true,
```

3. Run the test. It flashes the target:

```bash
python scripts/twister -T samples/hello_world -p pandora_stm32l496/stm32l496xx \
  --board-root "$LAB/boards" \
  --device-testing --device-serial "$TGT" --device-serial-baud 115200 \
  --west-runner openocd --west-flash="--cmd-pre-init=adapter serial $TGT_SN" \
  -j 1 --inline-logs -O "$SMOKE/run"
echo "Twister exit code $?"
```

The output ends with `1 of 1 executed test configurations passed (100.00%)` and `Twister exit code 0`.

4. Check the result, then leave the Zephyr tree:

```bash
grep -E '"status"' "$SMOKE/run/twister.json"                                # "status":"passed"
find "$SMOKE/run" -name handler.log -exec grep -ah -F 'Hello World!' {} +   # Hello World! pandora_stm32l496/stm32l496xx
unset ZEPHYR_BASE
cd "$LAB"
```

If the test fails, list the logs with `find "$SMOKE/run" -name '*.log'`:

| Failure | Log |
|---|---|
| Build | `twister.log`, `build.log` |
| Flash | `device.log` |
| No `Hello World!` | `handler.log`; check the serial jumpers (Section 1.2) |

#### 4.2.2 Manual flash

1. **Target flash command.** Set `TGT_ELF` to the firmware file, then flash it:

```bash
export TGT_ELF="$OUT/hello/zephyr/zephyr.elf"
ls -l "$TGT_ELF"
tgt_ocd -c "program {$TGT_ELF} verify reset exit"
```

The output includes `** Verified OK **`.

2. Open the target serial terminal (Section 4.2, step 4), then run the target reset command. The output ends with:

```text
*** Booting Zephyr OS build ccf07d45b531 ***
Hello World! pandora_stm32l496/stm32l496xx
```

#### 4.2.3 Host checks on the target

Close the target serial terminal, then run:

```bash
BENCH_HW=1 python -m pytest -q tests/test_hw_target.py   # 3 passed
```

The tests flash Hello World, reset the target, and leave Hello World running.

### 4.3 Stop at `main` with GDB

1. Terminal A: start the GDB server. Leave it running once it prints `Listening on port 3333 for gdb connections`:

```bash
tgt_ocd -c init -c 'reset halt'
```

2. Terminal B: open the ELF that is on the target:

```bash
source ./env.sh
arm-zephyr-eabi-gdb -q "$OUT/hello/zephyr/zephyr.elf"
```

3. Enter at the `(gdb)` prompt:

```gdb
target extended-remote 127.0.0.1:3333
monitor reset halt
tbreak main
continue
bt
list
info registers pc sp
detach
quit
```

`continue` stops at `main () at .../samples/hello_world/src/main.c:11`, and `pc` shows `<main>`.

4. Stop the server with Ctrl+C in terminal A, then run the target reset command.

### 4.4 GPIO shell

1. Run the target flash command (Section 4.2.2) with:

```bash
export TGT_ELF="$OUT/shell/zephyr/zephyr.elf"
```

2. Open the target serial terminal, run the target reset command, and press Enter. At the `uart:~$` prompt, enter:

```text
gpio devices
```

The list includes `gpio@48000400    gpiob`. Leave the pins in their default state and exit with Ctrl+].

3. Host checks on the shell:

```bash
BENCH_HW=1 python -m pytest -q tests/test_hw_shell.py    # 2 passed
```

The tests flash the GPIO shell again and leave it running.

## 5. Observer board

### 5.1 Connect and identify

1. Power off both boards, make the signal connections (Section 1.3), connect the observer's USB-to-serial connector to the host, and power both boards on. If Ubuntu runs in a virtual machine, also attach the `USB Serial` device to it.

2. Check that the serial port appears:

```bash
lsusb | grep -i 1a86               # 1a86:7523 QinHeng Electronics CH340 serial converter
lsusb -d 1a86:7523 | wc -l         # 1
ls -l /dev/serial/by-id/           # usb-1a86_USB_Serial-if00-port0 -> ../../ttyUSB0
```

3. Run this line on its own and paste the full `/dev/serial/by-id/...` path of the observer:

```bash
read -r -p 'Observer serial port > ' OBS
```

The bridge has no serial number, so this name identifies it only while no other CH340 is connected.

4. Set the bootloader sequences and check access:

```bash
export OBS OBS_GPIO='-dtr&rts,dtr,:-dtr&rts,-rts'
stty -F "$OBS" -a | head -n 1                  # no "Permission denied"
fuser -v "$OBS"                                # no output: the port is free
udevadm info --query=property --name="$OBS" | grep MM_DEVICE_IGNORE   # ID_MM_DEVICE_IGNORE=1
```

`OBS_GPIO` holds the stm32flash `-i` sequences of the Apollo, entry then exit: DTR off with RTS on holds the MCU in reset with BOOT0 high; DTR on starts the ROM bootloader; RTS off starts the application.

5. Save the target and observer values:

```bash
printf 'export TGT=%q\nexport TGT_SN=%q\nexport TGT_CFG=%q\nexport OBS=%q\nexport OBS_GPIO=%q\n' \
  "$TGT" "$TGT_SN" "$TGT_CFG" "$OBS" "$OBS_GPIO" > configs/local.env
```

### 5.2 Chip ID and backup

1. Read the chip ID through the ROM bootloader:

```bash
obs_stm32flash
```

The output includes `Device ID    : 0x0451 (STM32F76xxx/77xxx)` (H743: `0x0450`). The observer then restarts its application.

2. Set the chip variables of the observer firmware, then add them to `configs/local.env`.

**F767**

```bash
export CHIP=f767 FAMILY=stm32f7xx PART=STM32F767xx DMA_RAM=0x20020000
```

**H743**

```bash
export CHIP=h743 FAMILY=stm32h7xx PART=STM32H743xx DMA_RAM=0x30000000
```

```bash
printf 'export CHIP=%s FAMILY=%s PART=%s DMA_RAM=%s\n' "$CHIP" "$FAMILY" "$PART" "$DMA_RAM" >> configs/local.env
tail -n 1 configs/local.env    # export CHIP=f767 FAMILY=stm32f7xx PART=STM32F767xx DMA_RAM=0x20020000
```

3. Back up the factory firmware (F767: 1 MB, H743: 2 MB):

```bash
mkdir -p "$LAB/runs/apollo"
obs_stm32flash -r "$LAB/runs/apollo/factory-flash.bin" -S 0x08000000:1048576    # H743: 0x08000000:2097152
sha256sum "$LAB/runs/apollo/factory-flash.bin"
```

The read takes about 4 minutes and ends with `Done.`. If it stops with `Failed to read memory at address ...`, run it again: bytes were lost on the USB side.

To restore the backup:

```bash
obs_stm32flash -w "$LAB/runs/apollo/factory-flash.bin" -v
```

### 5.3 Observer firmware

The firmware is in `firmware/observer`.

1. Build it:

```bash
firmware/observer/build.sh
sha256sum -c configs/observer.sha256                                # build/f767/observer.bin: OK
arm-zephyr-eabi-objdump -h "$OUT/$CHIP/observer.elf" | grep -E 'isr_vector|\.dma'
```

`.isr_vector` starts at `08000000` and `.dma` at `DMA_RAM`. The checksum file holds the F767 image.

2. Flash it:

```bash
obs_stm32flash -w "$OUT/$CHIP/observer.bin" -v    # ... (100.00%) Done.
```

If flashing stops with an error, run it again. The ROM bootloader cannot be overwritten.

3. Host checks on the observer:

```bash
BENCH_HW=1 python -m pytest -q tests/test_hw_observer.py tests/test_hw_lines.py -k observer   # 18 passed
```

The tests flash the observer again and leave it running.

4. Optional check by hand. Exit with Ctrl+]:

```bash
python -m serial.tools.miniterm "$OBS" 115200 --eol LF
```

`PING` returns `O 1 f767 4000000 *E07F` and `PINS` returns `P 1 0 *F150`. Every reply ends with a checksum ([docs/protocol.md](docs/protocol.md)).

### 5.4 Wiring check

The target runs the GPIO shell (Section 4.4) and the observer runs its firmware (Section 5.3). Close all serial terminals, then run:

```bash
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

The check sets target pins PB10 and PB12 through the shell, reads them back on the target and with the observer's `PINS`, and leaves them as inputs. A failed check prints a hint: swapped wires, touching wires, or a channel that never changes. For other pins, see `python -m host.wirecheck --help`.

## 6. Target firmware

The firmware is in `firmware/target`. `core` holds the bench protocol on the control port (USART1 by registers) and the marker (PB12); it does not depend on the driver framework. `zephyr` builds it with Zephyr and enables the example's test port. `firmware/common` holds the protocol code shared with the observer. The build name, `<framework>-<class>-<version>`, is the second field of the `PING` reply ([docs/protocol.md](docs/protocol.md)).

### 6.1 Build

1. Choose the version:

```bash
export VARIANT=fixed ZEPHYR_BASE="$WS/zephyr"
```

or:

```bash
export VARIANT=before ZEPHYR_BASE="$WS/zephyr-before"
```

2. Build it:

```bash
export BLD="$OUT/zephyr-uart-$VARIANT"
git -C "$ZEPHYR_BASE" rev-parse HEAD        # $FIX or $OLD
git -C "$ZEPHYR_BASE" status --short        # no output
cmake -G Ninja -S firmware/target/zephyr -B "$BLD" \
  -DBOARD=pandora_stm32l496 -DLAB_VARIANT="$VARIANT" \
  -DZEPHYR_BASE="$ZEPHYR_BASE" \
  -DZephyr_DIR="$ZEPHYR_BASE/share/zephyr-package/cmake" \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build "$BLD" -j 4
```

If the build runs out of memory, use `-j 1`.

3. Check it:

```bash
grep -Fo "$ZEPHYR_BASE/drivers/serial/uart_stm32.c" "$BLD/compile_commands.json" | head -n 1
grep -A 14 'serial@40004800 {' "$BLD/zephyr/zephyr.dts" | grep -E 'pinctrl-0|dmas|dma-names'
grep -E '^CONFIG_(DMA_STM32_V2|UART_ASYNC_API|UART_USE_RUNTIME_CONFIGURE|DEBUG_INFO)=y' "$BLD/zephyr/.config"
unset ZEPHYR_BASE
```

The driver path lies in the chosen tree. The devicetree shows `usart3_tx_pb10`, `&dma1 0x2 0x2 0x20440` and `"tx"`, and all four options are `y`.

4. Repeat steps 1 to 3 for the other version, then check both images:

```bash
sha256sum -c configs/target.sha256         # both OK
```

### 6.2 Flash and check

1. Run the target flash command (Section 4.2.2) with:

```bash
export TGT_ELF="$OUT/zephyr-uart-fixed/zephyr/zephyr.elf"
```

2. Host checks on both boards:

```bash
BENCH_HW=1 python -m pytest -q tests/test_hw_target_firmware.py tests/test_hw_lines.py -k target   # 26 passed
```

The tests flash the observer and `zephyr-uart-fixed` and leave them running. For the other version, add `TGT_BUILD=zephyr-uart-before` before `BENCH_HW=1`.

3. Optional check by hand. Exit with Ctrl+]:

```bash
python -m serial.tools.miniterm "$TGT" 115200 --eol LF
```

`PING` returns `T 1 zephyr-uart-fixed 80000000 *13E8`, and `MARK 1` and `MARK 0` return `OK *F952`. In the observer terminal (Section 5.3, step 4), `PINS` then gives `P 1 1` and `P 1 0`.

## Example: Zephyr STM32 UART driver

| Item | Value |
|---|---|
| Software under test | `drivers/serial/uart_stm32.c`, asynchronous transmit with DMA |
| Versions | `fixed`: `ccf07d45`, "driver: uart: stm32: Clear buffer length only in UART TC event". `before`: `56446ffb`, its parent |
| Builds | `zephyr-uart-fixed` and `zephyr-uart-before` (Section 6) |
| Test case | Two `uart_tx()` calls on USART3; the second call starts at a chosen delay after the first |
| Observed signals | USART3 TX (PB10), and a marker GPIO (PB12) that is high during each call |
| Wiring | Section 1.3 |
