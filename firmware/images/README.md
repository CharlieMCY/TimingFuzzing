# Firmware images

`<driver>.hex` is the image of the target firmware with the adapter of one driver ([README](../../README.md) Section 7), with its checksum in `configs/target.sha256`. Besides the bench of this repository an image contains parts of the framework of its driver and of the libraries of the compiler. The licence texts are in [LICENSES](LICENSES).

| Images | Contain | Licence |
|---|---|---|
| `zephyr-` | Zephyr and the CMSIS core headers | Apache-2.0 |
| | The STM32Cube HAL for the STM32L4 as Zephyr ships it | BSD-3-Clause |
| | picolibc, the C library that Zephyr builds | BSD and similar licences: [picolibc.txt](LICENSES/picolibc.txt) |
| `hal-` | The STM32Cube HAL for the STM32L4 | BSD-3-Clause |
| | The CMSIS device files of ST with its start-up code, and the CMSIS core headers | Apache-2.0 |
| `chibios-` | The HAL, the start-up code and the OS-less abstraction layer of ChibiOS, and no kernel of ChibiOS | Apache-2.0 |
| | The CMSIS device files of ST that ChibiOS ships | BSD-3-Clause |
| `cmsis-` | The CMSIS-Driver for STM32, CMSIS 6, and the CMSIS device files of ST with its start-up code | Apache-2.0 |
| | The STM32Cube HAL for the STM32L4 | BSD-3-Clause |
| `rtthread-` | RT-Thread, and the CMSIS device files of ST with its start-up code as RT-Thread ships them | Apache-2.0 |
| | The STM32Cube HAL for the STM32L4 as RT-Thread ships it | BSD-3-Clause |
| `nuttx-` | NuttX with its own C library | Apache-2.0, with files under the other licences whose texts its LICENSE holds: [NuttX.txt](LICENSES/NuttX.txt) |
| `riot-` | RIOT. Its sources are at the commit of `firmware/sources.sh`, and `firmware/target/stacks/riot/build.sh` links them again | LGPL-2.1 |
| | The CMSIS files of Arm and ST | Apache-2.0 |
| `mbed-` | Mbed OS | Apache-2.0, and MIT for the files that its LICENSE.md lists |
| | The STM32Cube HAL for the STM32L4 as Mbed OS ships it | BSD-3-Clause |
| `hal-`, `chibios-`, `cmsis-`, `rtthread-`, `riot-`, `mbed-` | Parts of newlib, the C library of the compiler | BSD and similar licences: [newlib.txt](LICENSES/newlib.txt) |
| Any image | Arithmetic routines of libgcc, the runtime library of the compiler, where the compiled code calls them | GPL-3.0 with the GCC Runtime Library Exception: [libgcc.txt](LICENSES/libgcc.txt) |
