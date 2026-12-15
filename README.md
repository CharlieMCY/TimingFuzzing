# STMFuzzing: Three-Wire Timing Test for the STM32 Asynchronous UART Driver

**Host** Ubuntu 22.04.5 LTS, ARM64 (aarch64) · **Target board** Alientek Pandora STM32L475 · **Observer board** Alientek Apollo STM32F767 or STM32H743

This repository builds a test bench that measures how the Zephyr STM32 UART driver (`drivers/serial/uart_stm32.c`) handles a second asynchronous transmit request while the first one is still on the wire. It compares an upstream fix commit with its direct parent, using identical inputs on identical hardware.

The original build instructions (in Chinese) are in [构建说明.md](构建说明.md). This README uses the same section numbers. For every step it gives the commands, what to expect, and what was observed on the reference bench. Steps that need the boards are marked **Hardware**.

## The question

Pandora calls `uart_tx()` on USART3 twice in quick succession. The first request is A, the second is B.

**When DMA has already handed every byte of A to the UART, but the UART is still shifting A out on the pin, what does the driver do with B?**

| Label | Zephyr commit | Expected behaviour inside that window |
|---|---|---|
| `fixed` | `ccf07d45b531ec54cd2fb1eead901c480eecf062`, "driver: uart: stm32: Clear buffer length only in UART TC event" | `dma_tx.buffer_length` stays non-zero until the UART transmission-complete (TC) event, so B returns `-EBUSY` |
| `before` | `56446ffbe80d449628219d3ebe1b4f213ab100f4`, the direct parent | The DMA TX callback clears `dma_tx.buffer_length` as soon as DMA finishes, so B can be accepted while A is still being sent |

The two commits differ by one line in `uart_stm32_dma_tx_cb()`:

```diff
@@ -1532,8 +1532,6 @@ void uart_stm32_dma_tx_cb(const struct device *dma_dev, void *user_data,
 					stat.pending_length;
 	}
 
-	data->dma_tx.buffer_length = 0;
-
 	irq_unlock(key);
 }
```

`uart_stm32_async_tx()` returns `-EBUSY` only when `data->dma_tx.buffer_length != 0`.

Three jumper wires connect the two boards:

- **Yellow**: Pandora PB10 (USART3 TX) to Apollo PC6 (TIM3 channel 1). Apollo timestamps every edge of the UART data.
- **Blue**: Pandora PB12 (marker GPIO) to Apollo PC7 (TIM3 channel 2). Driven high just before each `uart_tx()` call and low as soon as it returns.
- **Black**: common ground.

The experiment proceeds in three steps. First Pandora raises one wire and Apollo sees the change. Then Pandora sends 8 bytes and the host rebuilds `55 28 2F 36 3D 44 4B 55` from the edges Apollo recorded. Finally the second call is added and both Zephyr versions are compared with the same inputs.

## Progress

| Stage (Section 13) | Sections | State on the reference bench |
|---|---|---|
| 1 Environment and wiring | 1 to 5 | Sections 2.2 to 3.2 done. Waiting for the `sudo` steps in Section 2.1 and 3.2 before Section 3.3. Sections 4 and 5 need the boards |
| 2 Two-board communication | 6, 7, first part of 8 | Not started |
| 3 Two-channel timing | 7.2, 8 (CAL and SKEW) | Not started |
| 4 Single transmit and decoding | 8, 10 | Not started |
| 5 Double transmit and timing | 8.3, 10.3 | Not started |
| 6 Automation | 10.5, 11, 12 | Not started |

Measured values for every step are kept in [docs/bench.md](docs/bench.md).

## Repository layout

| Path | Contents |
|---|---|
| `env.sh` | Environment for every new terminal (Section 2.3) |
| `firmware/observer/` | Apollo bare-metal capture firmware, shared by the F767 and H743 (Section 7) |
| `firmware/target/` | Pandora Zephyr application, built against both Zephyr versions (Section 8) |
| `host/`, `tests/` | Host-side control, decoding, checks and offline tests (Section 10) |
| `configs/` | Pinned Python package versions and bench configuration. `configs/local.toml` is machine-specific and ignored by Git |
| `docs/` | Bench record and message protocol |
| `.work/` (ignored) | Zephyr SDK, both Zephyr trees, west modules, downloads |
| `build/`, `runs/` (ignored) | Build output and experiment data. Back up formal data separately |

## 1. Hardware and wiring

### 1.1 What you need on the desk

Keep the USB cables (computer to board) separate from the jumper wires (board to board). The first automated test uses only the first row.

| Stage | Ubuntu side | Board side | Purpose |
|---|---|---|---|
| Pandora alone, and the two-board tests | One USB cable that carries data | Pandora connector labelled `ST_LINK` (`USB_ST_LINK` in the schematic) | Power, flashing, debugging, reset and the control serial port |
| Adding Apollo | A second USB data cable | The USB-to-serial connector on the Apollo base board. Power the board as marked on the base board | Commands to Apollo, edge timestamps back to the host |
| First flashing or debugging of Apollo | An external ST-LINK and its USB cable | Apollo SWD header, wired as in Section 5.1 | Updating the capture firmware. The probe can be removed after flashing; keep both board USB cables |

**Find the Pandora connectors.** Example: Alientek Pandora STM32L475VET6 V2.4. Turn the board so that the edge with the two USB connectors points right. The connector next to the ON/OFF switch is labelled `ST_LINK`; it is used for the whole experiment. The neighbouring `USB_OTG` connector belongs to the L475 application and stays unused. The on-board ST-LINK/V2-1 is already wired to the L475 debug pins, so SWD and the serial console run over board traces.

**Check the two serial jumpers.** Power off. Keep the USB connectors pointing right. Find the 2×2 header labelled TXD and RXD (`USART1` in the schematic). On V2.4 the square pad, pin 1, is at the bottom right. Each jumper bridges a left pin and a right pin, so the two jumpers look like two parallel horizontal rows. Leave them alone if they are already fitted this way.

| Jumper | Signals | How it is verified |
|---|---|---|
| Top row, left pin 3 to right pin 2 | `UART1_RX` (PA10) and `STLINK_TX` | Section 4.4: the board executes `gpio devices` typed on the computer |
| Bottom row, left pin 4 to right pin 1 | `UART1_TX` (PA9) and `STLINK_RX` | Section 4.2.1: the computer receives `Hello World!` |

Boot normally from internal Flash. For other board revisions, pair the same signals according to the matching schematic.

**Prepare Apollo and three jumper wires.** Either the F767 or the H743 works. If you have both, start with the F767; its DMA channel setup is more direct. Prepare one black, one yellow and one blue jumper wire, about 10 to 15 cm each. Fit them in Section 5 with both boards powered off, then power each board.

| Wire | Pandora V2.4 | Apollo F767 | Apollo H743 | Role |
|---|---|---|---|---|
| Black | J3-10, GND | GND | GND | Common reference |
| Yellow | J3-2, PB10 | PC6 | PC6 | UART data. Apollo TIM3 channel 1 records every edge |
| Blue | J3-3, PB12 | PC7 | PC7 | High before each call, low after it returns. TIM3 channel 2 records it |

**Find the Pandora header holes.** With the board oriented as above, J3 runs along the top edge. In the row nearer the centre of the board, find the square pin-1 pad at the far right and count to the left: the first four holes are PC4, PB10, PB12 and PB14. Pin 10, at the left end of that row, is GND. Pin 11, opposite it, is 3V3; leave it unconnected. For other revisions, match by signal name in the schematic.

**Find the Apollo pins.** Look for the silkscreen labels PC6 and PC7 first. On older F767 base boards use the camera/OLED connector P7, where `DCMI_D0` is PC6 and `DCMI_D1` is PC7. For the H743, open the old or the V2 schematic that matches your base board (Section 15), search for PC6 and PC7, and follow them through the core-board connector to the base-board header. Unplug any expansion module that uses these two pins.

### 1.2 How the three wires answer the question

| Question | Where it is read | Why there |
|---|---|---|
| How much data DMA still holds just before B is called | Pandora DMA1 channel 2 remaining-transfer count | A successful B may load a new length immediately, so the count is read before the call |
| When B starts and when it returns | Start and end of the second high pulse on the blue wire | Shows which part of the on-wire transmission the whole call overlaps |
| When A is really finished | End of the stop bit of byte 8 on the yellow wire (byte 32 in the 32-byte runs) | Locates the end of A even when B follows immediately |
| Which request a completion belongs to | Buffer address and length in the Pandora callback | A and B use separate buffers, so every notification can be matched |

Both signal wires feed the same Apollo timer. The host recovers the UART bytes from the yellow wire, and the blue wire alone marks both calls. Each board has its own USB control serial port. The UART shifts bits out; DMA moves bytes from memory into the UART. Even after DMA has moved the last byte into the UART, the UART still needs time to shift it out on the pin. That gap is the window under test.

## 2. Set up the repository on Ubuntu

### 2.1 Install tools

Check the system and architecture:

```bash
grep PRETTY_NAME /etc/os-release
uname -m
dpkg --print-architecture
python3 --version
df -h "$HOME"
```

The first three should print `Ubuntu 22.04.5 LTS`, `aarch64` and `arm64`. Keep about 8 GB free in your home directory. If Ubuntu runs in a virtual machine, pass the whole Pandora ST-LINK USB device through to it (Section 4.1).

```bash
sudo apt update
sudo apt install --yes git curl wget ca-certificates xz-utils file nano \
  build-essential cmake ninja-build gperf ccache device-tree-compiler \
  python3-dev python3-pip python3-venv python3-setuptools python3-wheel \
  libmagic1 libusb-1.0-0 libtinfo6 libncursesw6 usbutils udev telnet unzip psmisc
cmake --version
ninja --version
python3 --version
id -nG
```

Python 3.10 and CMake 3.22 from the Ubuntu archive are enough for both Zephyr versions. If `ninja-build`, `python3-venv` or another package cannot be found, install `software-properties-common`, run `sudo add-apt-repository universe` and `sudo apt update`, and try again.

The `dialout` group grants access to serial ports and `plugdev` grants access to debug probes. If either is missing from `id -nG`, run the command below, log out of the whole Ubuntu session, log back in, and check `id -nG` again.

```bash
sudo usermod -aG dialout,plugdev "$USER"
```

> **Reference bench, 2026-12-15.** Ubuntu 22.04.5 LTS, aarch64/arm64, Python 3.10.12, 23 GB free, 4 cores, 3.8 GiB RAM. Every package except `cmake` and `gperf` was already installed; `python3-dev` and `python3-venv` were satisfied by `python3.10-dev` and `python3.10-venv`. The user was in `plugdev` but not in `dialout`. `gperf` is optional for this Zephyr version (`cmake/modules/FindHostTools.cmake` only looks for it), but install it anyway. `cmake` is required by `setup.sh` (Section 3.2) and by every build.

### 2.2 Create the repository

The repository can live in any directory with an ASCII name. The reference bench uses `$HOME/STMFuzzing`; the original instructions default to `$HOME/pandora-uart-lab`.

If you received this repository, enter it and create the parts that Git does not track:

```bash
cd "$HOME/STMFuzzing"          # wherever you placed the repository
mkdir -p .work/downloads .work/z1 build runs
python3 -m venv .venv
source .venv/bin/activate
python -m pip install --upgrade pip
python -m pip install 'west==1.5.0'
west --version
command -v python
```

`command -v python` must point to `.venv/bin/python` inside the repository.

For the record, the repository itself was created with:

```bash
export LAB="$HOME/STMFuzzing"
cd "$LAB"
git init -b main
mkdir -p .work/downloads .work/z1 build runs firmware/target/src firmware/observer host tests configs docs
```

`.gitignore` lists one entry per line: `.work/`, `.venv/`, `build/`, `runs/`, `__pycache__/`, `*.pyc` and `configs/local.toml`. Check that it works; all five paths must be printed:

```bash
git check-ignore .work/downloads .venv/bin/python build/hello runs/example.jsonl configs/local.toml
```

> **Reference bench.** pip upgraded to 26.3.1, `West version: v1.5.0`, `python` resolved to `$LAB/.venv/bin/python`, and `git check-ignore` printed all five paths.

### 2.3 Environment for every new terminal

`env.sh` holds the block from the original Section 2.3. Source it in every new terminal before running the commands in this README:

```bash
source "$HOME/STMFuzzing/env.sh"
```

| Variable | Value | Meaning |
|---|---|---|
| `LAB` | the directory that contains `env.sh` | Repository root |
| `WS` | `$LAB/.work/z1` | West workspace holding both Zephyr trees |
| `OUT` | `$LAB/build` | Firmware build output |
| `FIX`, `OLD` | `ccf07d45…`, `56446ffb…` | The two Zephyr commits under test |
| `ZEPHYR_SDK_INSTALL_DIR` | `$LAB/.work/zephyr-sdk-0.17.0` | Zephyr SDK |
| `ZEPHYR_TOOLCHAIN_VARIANT` | `zephyr` | Use the SDK toolchain |
| `SDKHOST` | `$ZEPHYR_SDK_INSTALL_DIR/sysroots/$(uname -m)-pokysdk-linux/usr` | SDK host tools |
| `OCD`, `OPENOCD_SCRIPTS` | `$SDKHOST/bin/openocd`, `$SDKHOST/share/openocd/scripts` | OpenOCD shipped with the SDK |

`env.sh` also unsets `ZEPHYR_BASE` and `Zephyr_DIR`, activates `.venv`, puts the `arm-zephyr-eabi` toolchain at the front of `PATH` (only once, even if sourced again), and changes to `$LAB`.

It differs from the original block in two places. `LAB` is derived from the location of `env.sh` instead of being hard-coded. The architecture part of `SDKHOST` comes from `uname -m`, which evaluates to `aarch64` on ARM64, the same as the original.

## 3. Download the code under test and the toolchain

### 3.1 The Zephyr fix commit and its direct parent

The file under test is `drivers/serial/uart_stm32.c`. Git fetches only two levels of history. A worktree places the second version next to the first, so switching versions means switching directories.

```bash
source "$HOME/STMFuzzing/env.sh"
cd "$WS"
git init zephyr
git -C zephyr remote add origin https://github.com/zephyrproject-rtos/zephyr.git
git -C zephyr fetch --depth=2 origin "$FIX"
git -C zephyr checkout --detach "$FIX"
git -C zephyr log -2 --format='%H %s'
git -C zephyr diff --name-only "$OLD" "$FIX"
git -C zephyr diff "$OLD" "$FIX" -- drivers/serial/uart_stm32.c
cat zephyr/SDK_VERSION
```

Check three things:

| What you see | Meaning for the experiment |
|---|---|
| `ccf07d45…` and `56446ffb…` | The first is recorded as `fixed`, the second as `before` |
| Only `drivers/serial/uart_stm32.c` differs | The fix removes the early clearing of the TX length in the DMA TX callback. Both trees use the same module manifest |
| `SDK_VERSION` is `0.17.0` | The compiler version to download in Section 3.2 |

> **Reference bench.** `ccf07d45… driver: uart: stm32: Clear buffer length only in UART TC event`, `56446ffb… boards: renesas: rzg3s_smarc: Add CAN support`, one changed file, SDK `0.17.0`. The diff is the one shown under "The question".

West manages external modules and drives builds. Initialize it once. If the network drops, return to `$WS` and re-run the interrupted download command.

```bash
cd "$WS"
git -C zephyr worktree add --detach "$WS/zephyr-before" "$OLD"
git -C zephyr worktree list
west init -l zephyr
west topdir
west update --narrow -o=--depth=1 cmsis cmsis_6 hal_stm32
python -m pip install -r zephyr/scripts/requirements-base.txt
python -m pip install tomli tomli-w natsort tabulate ply junitparser pytest
python -m pip check
west list -f '{name} {revision} {path}' cmsis cmsis_6 hal_stm32
python -m pip freeze > "$LAB/configs/python-versions.txt"
```

`west topdir` must print `$WS`, and `pip check` must report that nothing is broken. `pyserial` comes with the base requirements, `tomli` and `tomli-w` read and write the local bench configuration, and the remaining packages are used by Twister. The three module revisions must start with `cmsis d1b8b20b`, `cmsis_6 783317a3` and `hal_stm32 6e4716f8`. Apollo also uses the chip headers from these modules.

> **Reference bench.** All matched: `cmsis d1b8b20b6278615b00e136374540eb1c00dcabe7`, `cmsis_6 783317a3072554acbac86cca2ff24928cbf98d30`, `hal_stm32 6e4716f8ac2c6e6159a958a836e1dcca06804456`, "No broken requirements found." The frozen list of 40 packages is committed as `configs/python-versions.txt`.

```bash
cd "$WS"
west boards | grep -i pandora
grep -E 'zephyr,(console|shell-uart)|usart1_tx_pa9|clock-frequency' zephyr/boards/alientek/pandora_stm32l475/pandora_stm32l475.dts
grep -nE 'uart_stm32_(async_tx|dma_tx_cb|isr)' zephyr/drivers/serial/uart_stm32.c
ls zephyr/tests/drivers/uart/uart_async_api
ls modules/hal/cmsis/CMSIS/Core/Include/core_cm7.h
ls modules/hal/stm32/stm32cube/stm32f7xx/soc/stm32f767xx.h
ls modules/hal/stm32/stm32cube/stm32h7xx/soc/stm32h743xx.h
```

The board name must be `pandora_stm32l475`. The board devicetree routes both the console and the shell to USART1 on PA9 and PA10; the test port will be USART3. The `uart_async_api` directory shows how upstream configures its asynchronous UART test.

> **Reference bench.** `pandora_stm32l475`; console and shell on `&usart1` with `usart1_tx_pa9`; CPU clock `DT_FREQ_M(80)`. In the `fixed` tree: `uart_stm32_isr` at line 1278, `uart_stm32_dma_tx_cb` at line 1516, `uart_stm32_async_tx` at line 1612. The `before` tree has an extra `data->dma_tx.buffer_length = 0;` at line 1535. All three chip headers are present.

### 3.2 Install the Zephyr SDK 0.17.0 for ARM64

`linux-aarch64` is the computer that runs the tools; `arm-zephyr-eabi` is the toolchain that produces STM32 code. The two archives total about 150 MiB.

```bash
cd "$LAB/.work/downloads"
export SDK_URL=https://github.com/zephyrproject-rtos/sdk-ng/releases/download/v0.17.0
export BASE_PKG="zephyr-sdk-0.17.0_linux-$(uname -m)_minimal.tar.xz"
export ARM_PKG="toolchain_linux-$(uname -m)_arm-zephyr-eabi.tar.xz"
curl -fL --retry 3 -o sha256.sum "$SDK_URL/sha256.sum"
curl -fL --retry 3 -o "$BASE_PKG" "$SDK_URL/$BASE_PKG"
curl -fL --retry 3 -o "$ARM_PKG" "$SDK_URL/$ARM_PKG"
grep -F "  $BASE_PKG" sha256.sum | sha256sum -c -
grep -F "  $ARM_PKG" sha256.sum | sha256sum -c -
```

On ARM64, `$(uname -m)` expands to `aarch64`, which gives exactly the package names of the original instructions.

> **Reference bench.** `zephyr-sdk-0.17.0_linux-aarch64_minimal.tar.xz` (45016036 bytes) and `toolchain_linux-aarch64_arm-zephyr-eabi.tar.xz` (111842624 bytes); both checks printed `OK`.

Extract after both checks print `OK`. `setup.sh -h` installs the host tools, including OpenOCD. `setup.sh` refuses to start unless `cmake` is on `PATH`, so finish Section 2.1 first.

```bash
cd "$LAB/.work/downloads"
tar -xJf "$BASE_PKG" -C "$LAB/.work"
tar -xJf "$ARM_PKG" -C "$ZEPHYR_SDK_INSTALL_DIR"
cd "$ZEPHYR_SDK_INSTALL_DIR"
./setup.sh -h
file "$ZEPHYR_SDK_INSTALL_DIR/arm-zephyr-eabi/bin/arm-zephyr-eabi-gcc"
arm-zephyr-eabi-gcc --version
arm-zephyr-eabi-gcc -dumpmachine
arm-zephyr-eabi-gdb --version
"$OCD" --version
ls "$OPENOCD_SCRIPTS"/target/stm32{l4x,f7x,h7x}.cfg
```

Check for `ARM aarch64`, GCC `12.2.0`, target `arm-zephyr-eabi`, GDB `12.1` and the three chip configuration files. Leave the SDK where it was extracted.

> **Reference bench.** `./setup.sh -h` first stopped with "Zephyr SDK setup requires 'cmake' to be installed" because `cmake` was missing. For `-h`, the script only checks for `cmake`; the actual work is one command, `./zephyr-sdk-aarch64-hosttools-standalone-0.9.sh -y -d .`, which was run directly from `$ZEPHYR_SDK_INSTALL_DIR` and finished with "SDK has been successfully set up". `./setup.sh -h` is re-run once `cmake` is installed. Results: `ELF 64-bit LSB executable, ARM aarch64`, `arm-zephyr-eabi-gcc (Zephyr SDK 0.17.0) 12.2.0`, `arm-zephyr-eabi`, `GNU gdb (Zephyr SDK 0.17.0) 12.1`, no missing shared libraries, `Open On-Chip Debugger 0.11.0+dev-00728-gb6f95a16c-dirty (2024-10-20-06:23)`, and `stm32f7x.cfg`, `stm32h7x.cfg`, `stm32l4x.cfg` all present.

On a fresh system, install the ST-LINK USB permission rules. If the lab already has a rule file with the same name, compare its ST-LINK entries and keep it if they already grant access. The rules give the `plugdev` group access to ST-LINK probes, including `0483:374b`, the usual ID of the Pandora on-board ST-LINK/V2-1.

```bash
sudo install -m 0644 "$SDKHOST/share/openocd/contrib/60-openocd.rules" /etc/udev/rules.d/60-openocd.rules
sudo udevadm control --reload-rules
```

Unplug and replug the probe so that the new rules take effect.

> **Reference bench.** No OpenOCD or ST-LINK rules existed under `/etc/udev/rules.d` or `/lib/udev/rules.d`, so the rules must be installed.

### 3.3 Build two upstream samples

Hello World tests flashing and the serial port. The GPIO shell lets you drive pins by hand, so the wiring can be verified before writing any firmware.

```bash
cd "$WS"
unset ZEPHYR_BASE Zephyr_DIR
west build --build-opt=-j4 -b pandora_stm32l475 -d "$OUT/hello" \
  zephyr/samples/hello_world -- \
  -DCONFIG_DEBUG_INFO=y -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
west build --build-opt=-j4 -b pandora_stm32l475 -d "$OUT/shell" \
  zephyr/samples/subsys/shell/shell_module -- \
  -DCONFIG_GPIO_SHELL=y -DCONFIG_DEBUG_INFO=y -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
arm-zephyr-eabi-size "$OUT/hello/zephyr/zephyr.elf" "$OUT/shell/zephyr/zephyr.elf"
grep -E '^CONFIG_(GPIO_SHELL|SHELL_BACKEND_SERIAL)=y' "$OUT/shell/zephyr/.config"
grep -E 'zephyr,(console|shell-uart)|gpiob:|usart1:' "$OUT/shell/zephyr/zephyr.dts"
```

**Pass criteria.** Both ELF files list a non-zero code size, both shell options are `y`, and GPIOB maps to `gpio@48000400`. Reference values for builds of this version: Hello World uses 14956 bytes of Flash, the GPIO shell 69536 bytes. If memory is tight, replace `--build-opt=-j4` with `--build-opt=-j1`.

> **Reference bench.** Pending: needs `cmake` from Section 2.1.
