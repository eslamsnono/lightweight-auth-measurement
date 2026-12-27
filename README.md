# Lightweight authentication schemes on constrained IoT devices: measurement code

This repository holds the firmware, the tools and the measured values for three published
authentication schemes on four microcontroller boards. For each scheme and board it gives
the run time, the flash and RAM use and the energy of the device side.

**This is measurement code, not a product.** The random numbers come from a simple test
generator that is not secure, so the firmware must not be used to protect real devices.

## Schemes

Only the device side (sensor side) of each scheme runs on the boards.

| Scheme | Year | Operations in one run on the device |
|---|---|---|
| Gope and Hwang | 2016 | 4 hash calls (SHA-256, output cut to 128 bits) |
| Braeken, variant with storage | 2020 | 1 SHAKE128 call |
| Li and Hu | 2024 | 2 elliptic-curve point multiplications and 5 hash calls (secp192r1 or secp256r1) |

## Boards

| Folder | Board | Microcontroller | Core | RAM | Flash | Clock in the measurements |
|---|---|---|---|---|---|---|
| `boards/arduino-nano` | Arduino Nano | ATmega328P | AVR (8-bit) | 2 KiB | 32 KiB | 16 MHz |
| `boards/stm32f103-maple` | Maple | STM32F103 | Cortex-M3 | 20 KiB | 128 KiB | 16 and 72 MHz |
| `boards/tiva-c-tm4c123gxl` | EK-TM4C123GXL | TM4C123GH6PM | Cortex-M4F | 32 KiB | 256 KiB | 16 and 80 MHz |
| `boards/nucleo-f446re` | Nucleo-F446RE | STM32F446RE | Cortex-M4F | 128 KiB | 512 KiB | 16 and 180 MHz |

## Bare-metal firmware

- No operating system and no vendor library: no Arduino core, no STM32 HAL, no TivaWare.
- The board code is written directly on the hardware registers. On the Nucleo-F446RE the
  register names come from the CMSIS header files, which contain no code.
- On the three Arm boards the start-up code and the linker script are part of this
  repository. The Arduino Nano uses the start-up code of avr-libc.
- From the C library the firmware uses only `memcpy`, `memset` and `strcmp`. The compiler
  adds its own helper routines for 64-bit arithmetic.
- The only outside code is micro-ecc (elliptic curves) and one assembly file of XKCP for
  each processor family (Keccak permutation). See `THIRD_PARTY.md`.

## Folders

| Folder | Content |
|---|---|
| `src/` | The three schemes, SHA-256, SHAKE128 and the command handler. The same C code runs on all boards and on the PC. |
| `boards/` | One folder for each board: clock setup, serial port, cycle counter, start-up code and linker script. |
| `host/` | PC program that runs the same device code, for the tests. |
| `gateway/` | PC side of the three schemes in Python (`lwgw.py`). It talks to a board over the serial port, checks every reply and records the cycle counts. |
| `tools/` | Scripts for the measurement series, the clock check, the size tables, the summary and the charts. |
| `results/` | The measured values as CSV files and the logs of the measurement series. |
| `third_party/` | The files of micro-ecc and XKCP that the build needs, with their licenses. |

## What is needed

- GNU Make
- Arm boards: `arm-none-eabi-gcc` (the measurements used GCC 12.3.1)
- Arduino Nano: `avr-gcc` and `avrdude` (the measurements used AVR-GCC 7.3.0)
- PC tests: a C compiler for the PC (`gcc`)
- Python 3 with `pyserial`
- To load the firmware: STM32CubeProgrammer and an ST-LINK (both ST boards), OpenOCD
  (EK-TM4C123GXL), the USB bootloader (Arduino Nano)

The paths of the tools are variables at the top of the `Makefile` (`TOOLDIR`, `PROG`,
`AVRDIR`, `OPENOCD`). Set them on the command line, for example
`make f103 TOOLDIR=/path/to/arm-gcc/bin`.

## Build

```
make test                      PC tests of the three schemes and the hash functions
make f446                      Nucleo-F446RE, all schemes and the self-tests
make f103                      STM32F103 Maple
make tiva                      EK-TM4C123GXL
make nano VARIANT=gope MEAS=1  Arduino Nano, one scheme in each firmware
```

Options, the same for all boards where they apply:

| Option | Values | Meaning |
|---|---|---|
| `VARIANT` | `all`, `base`, `gope`, `braeken`, `lihu` | Schemes in the firmware. `base` has no scheme. |
| `CURVE` | `192`, `256` | Curve of Li and Hu: secp192r1 or secp256r1 |
| `OPT` | `-Os`, `-O2` | Compiler optimization |
| `CLOCK` | `16`, or the highest clock of the board (`72`, `80`, `180`) | Processor clock in MHz |
| `ENERGY=1` | STM32F103 only | Build for the current readings (LED off, sleep command) |

The comment at the top of the `Makefile` lists all commands, including the ones that load
the firmware (`make flash`, `make f103-flash`, `make tiva-flash`, `make nano-flash`).

## Measurements

**Memory.** Each scheme is built into its own firmware, and one firmware has no scheme.
The flash and the static RAM come from the `size` tool:

```
make sizes
make nano-sizes
make tiva-sizes
make f103-sizes
```

The stack use of a run is measured on the board: the free RAM is filled with a pattern,
and the part that a run has overwritten is its stack use.

**Run time.** The PC sends the input message of a scheme, and the board runs the device
side once and returns the output message with the number of processor cycles. One script
for each board builds, loads and measures all settings:

```
py tools/run_matrix.py COM13          Nucleo-F446RE
py tools/run_matrix_f103.py COM13     STM32F103 Maple
py tools/run_matrix_tiva.py COM15     EK-TM4C123GXL
py tools/run_matrix_nano.py COM14     Arduino Nano
py tools/summary.py results           one summary table from all result files
```

The serial port names are examples. Each series first runs the self-tests and compares
the clock of the board with the clock of the PC.

**Energy.** A command starts an endless loop of one scheme, and the supply current is read
from a laboratory power supply. The energy of one run is the supply voltage of the
processor times the processor current times the run time. The supply voltage of the
processor is 3.3 V on the three Arm boards and the measured 4.99 V on the Arduino Nano.
The processor current is the reading during the loop minus the base reading of the board.
The readings are in `results/energy_*.csv`.

## Results

- `results/summary.csv`: run time, cycles and stack use for every board and setting
- `results/sizes.csv`: flash and static RAM of every firmware
- `results/energy_*.csv`: current readings and energy for each board
- the other CSV files: the single measurement series, with one file for each setting

## Limits

- The random number generator is a test generator and is not secure.
- The radio is not part of the measurements. All values are for the processor only.
- The display of the power supply has steps of 1 mA, so the energy values carry an
  uncertainty of about 6% to 10%.
- The resynchronization phase of Li and Hu and the variant of Braeken without storage are
  not implemented.

## License

The code and the results that were written for this work are released into the public
domain under the Unlicense (see `LICENSE`). Anyone may use, copy and change them for any
purpose.

The outside files (micro-ecc, XKCP and the CMSIS header files) are not covered by this
release. They keep their own licenses, which are listed in `THIRD_PARTY.md`.
