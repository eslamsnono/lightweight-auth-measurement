# Outside code in this repository

All other files were written for this work and are released under the Unlicense (see `LICENSE`).

| Files | Origin | Version | License |
|---|---|---|---|
| `third_party/micro-ecc/` (source files of the top folder) | micro-ecc, https://github.com/kmackay/micro-ecc | commit `13d27b5c093ff99246b87bad0b4e496afcd5fa41` | BSD 2-Clause, see `third_party/micro-ecc/LICENSE.txt` |
| `third_party/XKCP/lib/low/KeccakP-1600/ARM/KeccakP-1600-inplace-32bi-armv7m-le-gcc.s` | eXtended Keccak Code Package, https://github.com/XKCP/XKCP | commit `79847d2922fff4470ca640dfa9de4fd9ea8be43a` | CC0 1.0 (stated in the file), see `third_party/XKCP/LICENSE` |
| `third_party/XKCP/lib/low/KeccakP-1600/AVR8/KeccakP-1600-avr8-fast.s` | the same | the same | CC0 1.0 (stated in the file) |
| `boards/arduino-nano/KeccakP-1600-avr8-fast-irqsafe.s` | changed copy of the AVR8 file above | made by `tools/patch_xkcp_avr8.py` | CC0 1.0 |
| `boards/nucleo-f446re/cmsis/cmsis_*.h`, `core_cm4.h`, `mpu_armv7.h` | Arm CMSIS-Core | as shipped with STM32CubeIDE 1.16.1 | Apache-2.0 (stated in the files) |
| `boards/nucleo-f446re/cmsis/stm32f446xx.h`, `stm32f4xx.h`, `system_stm32f4xx.h` | STMicroelectronics CMSIS device files for STM32F4 | as shipped with STM32CubeIDE 1.16.1 | see the notice in the files |

## The one change to the XKCP file for AVR

The downloaded assembly file for 8-bit AVR keeps five temporary values just below the
stack pointer. An interrupt that arrives during the permutation overwrites them, and the
hash result is then wrong. The changed copy keeps these values one byte higher on the
stack. Every changed line is marked with `LWAUTH`, and `tools/patch_xkcp_avr8.py` makes
the changed copy from the downloaded file.

## micro-ecc settings

One curve in each build (secp192r1 or secp256r1), no signature code, constant-time code,
and the low-level point functions switched on. The settings are in the `Makefile`
(`UECC_DEFS`).
