# Firmware images used for the results

`<adapter>-<version>.hex` is the image of a campaign in [docs/findings.md](../../docs/findings.md), with its checksum in `configs/target.sha256`. [build.sh](build.sh) builds each of them from the sources and lists the patches it contains.

The images contain Zephyr and CMSIS (Apache-2.0), the STM32Cube HAL for the STM32L4 (BSD-3-Clause) and picolibc (BSD and similar licences). The licence texts are in [LICENSES](LICENSES). The images `.p1`, `.p12` and `.p123` contain changed files of Zephyr or of the HAL; the changes are in [patches](../../patches).
