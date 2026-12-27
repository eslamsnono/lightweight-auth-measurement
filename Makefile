# Lightweight-authentication measurements: three schemes, PC test program and bare-metal firmware.
#
#   make test                      build the PC test programs and run all protocol tests
#   make f446                      build the firmware for the NUCLEO-F446RE (all schemes)
#   make f446 CURVE=192            the same with the 192-bit curve for the Li and Hu scheme
#   make f446 OPT=-O2 CLOCK=180    other compiler setting or clock (16 or 180 MHz)
#   make f446 OSC=hsi              internal oscillator in place of the 8 MHz ST-LINK crystal clock
#   make f446 KECCAK=plain         own plain C SHAKE128 in place of the XKCP assembly
#   make f446 VARIANT=gope         firmware with one scheme only: base, gope, braeken, lihu, all
#   make sizes                     build every variant and print the flash and RAM table
#   make flash                     load the firmware through the ST-LINK
#
#   make nano VARIANT=gope         firmware for the Arduino Nano with one scheme only
#                                  (base, gope, braeken, lihu); this is the build for the size table
#   make nano VARIANT=gope MEAS=1  the same plus the self-test and repeat commands; this is the
#                                  build that is loaded and measured (VARIANT=all: all schemes)
#   make nano ... SHA=uecc         SHA-256 from micro-ecc (assembly on this processor) in place
#                                  of our own plain C SHA-256
#   make nano-flash VARIANT=... MEAS=1 NANO_PORT=COM14    load it through the USB bootloader
#   make nano-sizes                build every Nano variant and print the flash and RAM table
#
#   make tiva                      firmware for the TI EK-TM4C123GXL (all schemes), 16 MHz crystal
#   make tiva CLOCK=80             the same at 80 MHz through the PLL; CURVE, OPT, VARIANT, KECCAK
#                                  work as for the F446RE; OSC=piosc uses the internal oscillator
#   make tiva-flash                load it through the debug part of the board with OpenOCD
#   make tiva-sizes                build every variant and print the flash and RAM table
#
#   make f103                      firmware for the STM32F103 Maple board (all schemes), 8 MHz
#                                  crystal x 2 = 16 MHz
#   make f103 CLOCK=72             the same at 72 MHz; CURVE, OPT, VARIANT, KECCAK work as for the
#                                  F446RE; OSC=hsi uses the internal oscillator (16 or 64 MHz)
#   make f103 ENERGY=1             build for the current readings: LED off, and a sleep command
#                                  on the serial line for the base reading
#   make f103-flash                load it through an ST-LINK on the debug pins PA13 and PA14
#   make f103-sizes                build every variant and print the flash and RAM table
#   make clean
#
# No recipe uses shell features, so this works from PowerShell, cmd and Git Bash.

TOOLDIR ?= C:/ST/STM32CubeIDE_1.16.1/STM32CubeIDE/plugins/com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.12.3.rel1.win32_1.0.200.202406191623/tools/bin
CROSS   := $(TOOLDIR)/arm-none-eabi-
PROG    ?= C:/Program Files/STMicroelectronics/STM32Cube/STM32CubeProgrammer/bin/STM32_Programmer_CLI.exe
HOSTCC  ?= gcc
PY      ?= py

VARIANT    ?= all
CURVE      ?= 256
OPT        ?= -Os
CLOCK      ?= 16
UECC_LEVEL ?= 2
KECCAK     ?= xkcp
OSC        ?= hse
EXTRA      ?=

# ---- micro-ecc settings: one curve, no ECDSA, constant-time code, low-level point functions
ifeq ($(CURVE),192)
CURVE_DEFS := -DuECC_SUPPORTS_secp192r1=1 -DuECC_SUPPORTS_secp256r1=0
else ifeq ($(CURVE),256)
CURVE_DEFS := -DuECC_SUPPORTS_secp192r1=0 -DuECC_SUPPORTS_secp256r1=1
else
$(error CURVE must be 192 or 256)
endif
UECC_DEFS := -DuECC_ENABLE_VLI_API=1 -DuECC_CONSTANT_TIME=1 -DuECC_SUPPORTS_ECDSA=0 \
             -DuECC_SUPPORT_COMPRESSED_POINT=0 -DuECC_OPTIMIZATION_LEVEL=$(UECC_LEVEL) \
             -DuECC_SUPPORTS_secp160r1=0 -DuECC_SUPPORTS_secp224r1=0 -DuECC_SUPPORTS_secp256k1=0 \
             $(CURVE_DEFS) -DLIHU_CURVE=$(CURVE)

# ---- which schemes are in the firmware
ifeq ($(VARIANT),all)
VDEFS :=
else ifeq ($(VARIANT),base)
VDEFS := -DWITH_GOPE=0 -DWITH_BRAEKEN=0 -DWITH_LIHU=0 -DWITH_SELFTEST=0 -DWITH_REPLAY=0
else ifeq ($(VARIANT),gope)
VDEFS := -DWITH_GOPE=1 -DWITH_BRAEKEN=0 -DWITH_LIHU=0 -DWITH_SELFTEST=0 -DWITH_REPLAY=0
else ifeq ($(VARIANT),braeken)
VDEFS := -DWITH_GOPE=0 -DWITH_BRAEKEN=1 -DWITH_LIHU=0 -DWITH_SELFTEST=0 -DWITH_REPLAY=0
else ifeq ($(VARIANT),lihu)
VDEFS := -DWITH_GOPE=0 -DWITH_BRAEKEN=0 -DWITH_LIHU=1 -DWITH_SELFTEST=0 -DWITH_REPLAY=0
else
$(error VARIANT must be all, base, gope, braeken or lihu)
endif

INCS := -Isrc -Ithird_party/micro-ecc
SRCS := sha256.c keccak.c util.c gope.c braeken.c lihu.c proto.c uECC.c
vpath %.c src third_party/micro-ecc boards/nucleo-f446re boards/arduino-nano boards/tiva-c-tm4c123gxl boards/stm32f103-maple

.PHONY: all host test f446 sizes flash nano nano-flash nano-sizes tiva tiva-flash tiva-sizes \
        f103 f103-flash f103-sizes clean
all: test f446

# ------------------------------------------------------------------ PC test program
HB   := build/host
HEXE := $(HB)/sensor$(CURVE).exe
HSRC := $(addprefix src/,$(filter-out uECC.c,$(SRCS))) third_party/micro-ecc/uECC.c host/main_host.c

host: $(HEXE)

$(HEXE): $(HSRC) $(wildcard src/*.h) | $(HB)
	@echo HOSTCC $@
	@$(HOSTCC) -std=c99 -O2 -Wall -Wextra $(INCS) -Ihost/shim -DOUT_MAX_LEN=512 $(UECC_DEFS) $(HSRC) -o $@

$(HB):
	@$(PY) -c "import os,sys; os.makedirs(sys.argv[1], exist_ok=True)" $@

test:
	@$(MAKE) --no-print-directory host CURVE=256
	@$(MAKE) --no-print-directory host CURVE=192
	$(PY) gateway/lwgw.py --exe build/host/sensor256.exe test
	$(PY) gateway/lwgw.py --exe build/host/sensor192.exe test

# ------------------------------------------------------------------ NUCLEO-F446RE firmware
# ---- SHAKE128 on the board: the Keccak team's XKCP assembly for ARMv7-M, or own plain C
XKCP_DIR := third_party/XKCP/lib/low/KeccakP-1600/ARM
XKCP_ASM := KeccakP-1600-inplace-32bi-armv7m-le-gcc.s
ifeq ($(KECCAK),xkcp)
KDEFS := -DKECCAK_BACKEND=1
KOBJ  := xkcp_keccak.o
KTAG  :=
else ifeq ($(KECCAK),plain)
KDEFS := -DKECCAK_BACKEND=0
KOBJ  :=
KTAG  := -plainkeccak
else
$(error KECCAK must be xkcp or plain)
endif

ifeq ($(OSC),hse)
ODEFS := -DOSC_HSE=1
OTAG  :=
else ifeq ($(OSC),hsi)
ODEFS := -DOSC_HSE=0
OTAG  := -hsi
else ifeq ($(OSC),piosc)
ODEFS := -DOSC_HSE=1
OTAG  :=
else
$(error OSC must be hse, hsi or (TIVA-C only) piosc)
endif

B      := build/f446/$(VARIANT)-c$(CURVE)$(OPT)-$(CLOCK)mhz$(KTAG)$(OTAG)
T_SRCS := $(SRCS) board.c startup.c
T_OBJS := $(addprefix $(B)/,$(T_SRCS:.c=.o)) $(addprefix $(B)/,$(KOBJ))
T_ARCH := -mcpu=cortex-m4 -mthumb -mfloat-abi=soft
T_CFLAGS := $(T_ARCH) -std=gnu99 $(OPT) -Wall -Wextra -ffunction-sections -fdata-sections \
            -fomit-frame-pointer -g $(INCS) -Iboards/nucleo-f446re/cmsis -DSTM32F446xx -DCLOCK_MHZ=$(CLOCK) \
            $(UECC_DEFS) $(VDEFS) $(KDEFS) $(ODEFS) $(EXTRA) -MMD -MP
T_LDFLAGS := -T boards/nucleo-f446re/f446re.ld -nostartfiles --specs=nano.specs --specs=nosys.specs \
             -Wl,--gc-sections -Wl,-Map=$(B)/lwauth.map

f446: $(B)/lwauth.elf

$(B)/lwauth.elf: $(T_OBJS) boards/nucleo-f446re/f446re.ld
	@echo LINK $@
	@$(CROSS)gcc $(T_ARCH) $(OPT) $(T_OBJS) $(T_LDFLAGS) -o $@
	@$(CROSS)objcopy -O binary $@ $(B)/lwauth.bin
	@$(CROSS)size $@

$(B)/xkcp_keccak.o: $(XKCP_DIR)/$(XKCP_ASM) | $(B)
	@echo AS $<
	@$(CROSS)gcc $(T_ARCH) -c $< -o $@

$(B)/%.o: %.c | $(B)
	@echo CC $<
	@$(CROSS)gcc $(T_CFLAGS) -c $< -o $@

$(B):
	@$(PY) -c "import os,sys; os.makedirs(sys.argv[1], exist_ok=True)" $@

-include $(patsubst %.o,%.d,$(filter-out %/xkcp_keccak.o,$(T_OBJS)))

sizes:
	@$(MAKE) --no-print-directory f446 VARIANT=base
	@$(MAKE) --no-print-directory f446 VARIANT=gope
	@$(MAKE) --no-print-directory f446 VARIANT=braeken
	@$(MAKE) --no-print-directory f446 VARIANT=lihu CURVE=192
	@$(MAKE) --no-print-directory f446 VARIANT=lihu CURVE=256
	@$(MAKE) --no-print-directory f446 VARIANT=all CURVE=192
	@$(MAKE) --no-print-directory f446 VARIANT=all CURVE=256
	$(PY) tools/sizes.py "$(CROSS)size" build/f446 $(OPT) $(CLOCK) "$(KTAG)$(OTAG)"

flash: $(B)/lwauth.elf
	"$(PROG)" -c port=SWD -w $(B)/lwauth.bin 0x08000000 -v -rst

# ------------------------------------------------------------------ Arduino Nano firmware
# ATmega328P, 16 MHz, 2 KB RAM. One scheme per firmware, because all three do not fit in the RAM.
AVRDIR    ?= C:/Program Files (x86)/Arduino/hardware/tools/avr
AVRCC     := $(AVRDIR)/bin/avr-gcc
NANO_PORT ?= COM14
NANO_BAUD ?= 115200
MEAS      ?= 0
# buffers of the command handler on the Nano: longest hex argument and longest reply, in bytes
NANO_BIN  ?= 240
NANO_OUT  ?= 128

# MEAS=1 builds also hold the saved-run commands and the loop without a PC (LW_STANDALONE)
ifeq ($(MEAS),0)
NVDEFS := $(VDEFS)
NTAG   :=
NADEFS :=
else ifeq ($(VARIANT),gope)
NVDEFS := -DWITH_GOPE=1 -DWITH_BRAEKEN=0 -DWITH_LIHU=0 -DWITH_SELFTEST=1 -DWITH_REPLAY=1
NTAG   := -meas
else ifeq ($(VARIANT),braeken)
NVDEFS := -DWITH_GOPE=0 -DWITH_BRAEKEN=1 -DWITH_LIHU=0 -DWITH_SELFTEST=1 -DWITH_REPLAY=1
NTAG   := -meas
else ifeq ($(VARIANT),lihu)
# no repeat commands: they keep two more copies of the sensor state, which do not fit
NVDEFS := -DWITH_GOPE=0 -DWITH_BRAEKEN=0 -DWITH_LIHU=1 -DWITH_SELFTEST=1 -DWITH_REPLAY=0
NTAG   := -meas
else ifeq ($(VARIANT),base)
NVDEFS := -DWITH_GOPE=0 -DWITH_BRAEKEN=0 -DWITH_LIHU=0 -DWITH_SELFTEST=1 -DWITH_REPLAY=0
NTAG   := -meas
else
NVDEFS := -DWITH_REPLAY=0
NTAG   := -meas
endif

# SHA-256 on the Nano: own plain C code, or the one of micro-ecc with its AVR assembly
SHA ?= plain
ifeq ($(SHA),plain)
NSDEFS :=
NSTAG  :=
else ifeq ($(SHA),uecc)
NSDEFS := -DSHA256_BACKEND=1 -DuECC_SUPPORTS_SHA256=1 -DuECC_EMBEDDED_SHA_ASM=1
NSTAG  := -shauecc
else
$(error SHA must be plain or uecc)
endif

ifneq ($(MEAS),0)
NADEFS := -DLW_STANDALONE=1
endif
NB       := build/nano/$(VARIANT)-c$(CURVE)$(OPT)$(NSTAG)$(NTAG)
N_SRCS   := $(SRCS) board_nano.c
N_OBJS   := $(addprefix $(NB)/,$(N_SRCS:.c=.o)) $(NB)/xkcp_keccak_avr8.o
N_ARCH   := -mmcu=atmega328p
N_CFLAGS := $(N_ARCH) -std=gnu99 $(OPT) -Wall -Wextra -ffunction-sections -fdata-sections -g \
            $(INCS) -DF_CPU=16000000UL -DKECCAK_BACKEND=1 -DLW_STREAM_INPUT=1 -DLW_IDENT_CAPS=1 \
            -DBIN_MAX_LEN=$(NANO_BIN) -DOUT_MAX_LEN=$(NANO_OUT) $(UECC_DEFS) $(NVDEFS) $(NSDEFS) $(NADEFS) $(EXTRA) -MMD -MP
# SHAKE128 on the Nano: the XKCP assembly for 8-bit AVR, in the copy that is safe with
# interrupts (made by tools/patch_xkcp_avr8.py, which explains the one change). The downloaded
# file is third_party/XKCP/lib/low/KeccakP-1600/AVR8/KeccakP-1600-avr8-fast.s; with it the
# hash is wrong whenever the timer interrupt arrives during the permutation.
XKCP_AVR ?= boards/arduino-nano/KeccakP-1600-avr8-fast-irqsafe.s

nano: $(NB)/lwauth.elf

$(NB)/lwauth.elf: $(N_OBJS)
	@echo LINK $@
	@"$(AVRCC)" $(N_ARCH) $(OPT) $(N_OBJS) -Wl,--gc-sections -Wl,-Map=$(NB)/lwauth.map -o $@
	@"$(AVRDIR)/bin/avr-objcopy" -O ihex -R .eeprom $@ $(NB)/lwauth.hex
	@"$(AVRDIR)/bin/avr-size" $@

$(NB)/xkcp_keccak_avr8.o: $(XKCP_AVR) | $(NB)
	@echo AS $<
	@"$(AVRCC)" $(N_ARCH) -x assembler-with-cpp -c $< -o $@

$(NB)/%.o: %.c | $(NB)
	@echo CC $<
	@"$(AVRCC)" $(N_CFLAGS) -c $< -o $@

$(NB):
	@$(PY) -c "import os,sys; os.makedirs(sys.argv[1], exist_ok=True)" $@

-include $(patsubst %.o,%.d,$(filter-out %/xkcp_keccak_avr8.o,$(N_OBJS)))

nano-flash: $(NB)/lwauth.elf
	"$(AVRDIR)/bin/avrdude" -C "$(AVRDIR)/etc/avrdude.conf" -c arduino -p m328p -P $(NANO_PORT) \
	    -b $(NANO_BAUD) -U flash:w:$(NB)/lwauth.hex:i

nano-sizes:
	@$(MAKE) --no-print-directory nano VARIANT=base
	@$(MAKE) --no-print-directory nano VARIANT=gope
	@$(MAKE) --no-print-directory nano VARIANT=braeken
	@$(MAKE) --no-print-directory nano VARIANT=lihu CURVE=192
	@$(MAKE) --no-print-directory nano VARIANT=lihu CURVE=256
	$(PY) tools/sizes.py "$(AVRDIR)/bin/avr-size" build/nano $(OPT) nano "$(NSTAG)"

# ------------------------------------------------------------------ TI EK-TM4C123GXL firmware
# TM4C123GH6PM, Cortex-M4, 32 KB RAM, 256 KB flash. Same sources and compiler as the F446RE.
OPENOCD   ?= third_party/openocd/xpack-openocd-0.12.0-7/bin/openocd.exe
TIVA_CFG  ?= board/ti_ek-tm4c123gxl.cfg
ifeq ($(OSC),piosc)
VODEFS := -DOSC_MAIN=0
VOTAG  := -piosc
else
VODEFS := -DOSC_MAIN=1
VOTAG  :=
endif

VB       := build/tiva/$(VARIANT)-c$(CURVE)$(OPT)-$(CLOCK)mhz$(KTAG)$(VOTAG)
V_SRCS   := $(SRCS) board_tiva.c startup_tiva.c
V_OBJS   := $(addprefix $(VB)/,$(V_SRCS:.c=.o)) $(addprefix $(VB)/,$(KOBJ))
V_CFLAGS := $(T_ARCH) -std=gnu99 $(OPT) -Wall -Wextra -ffunction-sections -fdata-sections \
            -fomit-frame-pointer -g $(INCS) -Iboards/tiva-c-tm4c123gxl -DCLOCK_MHZ=$(CLOCK) \
            $(UECC_DEFS) $(VDEFS) $(KDEFS) $(VODEFS) $(EXTRA) -MMD -MP
V_LDFLAGS := -T boards/tiva-c-tm4c123gxl/tm4c123gh6pm.ld -nostartfiles --specs=nano.specs --specs=nosys.specs \
             -Wl,--gc-sections -Wl,-Map=$(VB)/lwauth.map

tiva: $(VB)/lwauth.elf

$(VB)/lwauth.elf: $(V_OBJS) boards/tiva-c-tm4c123gxl/tm4c123gh6pm.ld
	@echo LINK $@
	@$(CROSS)gcc $(T_ARCH) $(OPT) $(V_OBJS) $(V_LDFLAGS) -o $@
	@$(CROSS)objcopy -O binary $@ $(VB)/lwauth.bin
	@$(CROSS)size $@

$(VB)/xkcp_keccak.o: $(XKCP_DIR)/$(XKCP_ASM) | $(VB)
	@echo AS $<
	@$(CROSS)gcc $(T_ARCH) -c $< -o $@

$(VB)/%.o: %.c | $(VB)
	@echo CC $<
	@$(CROSS)gcc $(V_CFLAGS) -c $< -o $@

$(VB):
	@$(PY) -c "import os,sys; os.makedirs(sys.argv[1], exist_ok=True)" $@

-include $(patsubst %.o,%.d,$(filter-out %/xkcp_keccak.o,$(V_OBJS)))

tiva-flash: $(VB)/lwauth.elf
	"$(OPENOCD)" -f $(TIVA_CFG) -c "program $(VB)/lwauth.elf verify reset exit"

tiva-sizes:
	@$(MAKE) --no-print-directory tiva VARIANT=base
	@$(MAKE) --no-print-directory tiva VARIANT=gope
	@$(MAKE) --no-print-directory tiva VARIANT=braeken
	@$(MAKE) --no-print-directory tiva VARIANT=lihu CURVE=192
	@$(MAKE) --no-print-directory tiva VARIANT=lihu CURVE=256
	@$(MAKE) --no-print-directory tiva VARIANT=all CURVE=192
	@$(MAKE) --no-print-directory tiva VARIANT=all CURVE=256
	$(PY) tools/sizes.py "$(CROSS)size" build/tiva $(OPT) $(CLOCK) "$(KTAG)$(VOTAG)" tiva

# ------------------------------------------------------------------ STM32F103 (Maple) firmware
# STM32F103xB, Cortex-M3, 20 KB RAM, 128 KB flash. Same sources and compiler as the F446RE.
ENERGY   ?= 0
ifeq ($(ENERGY),0)
FEDEFS :=
FETAG  :=
else
FEDEFS := -DLW_LED=0 -DLW_SLEEP=1
FETAG  := -energy
endif
FB       := build/f103/$(VARIANT)-c$(CURVE)$(OPT)-$(CLOCK)mhz$(KTAG)$(OTAG)$(FETAG)
F_SRCS   := $(SRCS) board_f103.c startup_f103.c
F_OBJS   := $(addprefix $(FB)/,$(F_SRCS:.c=.o)) $(addprefix $(FB)/,$(KOBJ))
F_ARCH   := -mcpu=cortex-m3 -mthumb
F_CFLAGS := $(F_ARCH) -std=gnu99 $(OPT) -Wall -Wextra -ffunction-sections -fdata-sections \
            -fomit-frame-pointer -g $(INCS) -Iboards/stm32f103-maple -DCLOCK_MHZ=$(CLOCK) \
            $(UECC_DEFS) $(VDEFS) $(KDEFS) $(ODEFS) $(FEDEFS) $(EXTRA) -MMD -MP
F_LDFLAGS := -T boards/stm32f103-maple/stm32f103xb.ld -nostartfiles --specs=nano.specs --specs=nosys.specs \
             -Wl,--gc-sections -Wl,-Map=$(FB)/lwauth.map

f103: $(FB)/lwauth.elf

$(FB)/lwauth.elf: $(F_OBJS) boards/stm32f103-maple/stm32f103xb.ld
	@echo LINK $@
	@$(CROSS)gcc $(F_ARCH) $(OPT) $(F_OBJS) $(F_LDFLAGS) -o $@
	@$(CROSS)objcopy -O binary $@ $(FB)/lwauth.bin
	@$(CROSS)size $@

$(FB)/xkcp_keccak.o: $(XKCP_DIR)/$(XKCP_ASM) | $(FB)
	@echo AS $<
	@$(CROSS)gcc $(F_ARCH) -c $< -o $@

$(FB)/%.o: %.c | $(FB)
	@echo CC $<
	@$(CROSS)gcc $(F_CFLAGS) -c $< -o $@

$(FB):
	@$(PY) -c "import os,sys; os.makedirs(sys.argv[1], exist_ok=True)" $@

-include $(patsubst %.o,%.d,$(filter-out %/xkcp_keccak.o,$(F_OBJS)))

# The ST-LINK stays connected to a running chip (hot plug), because the reset pin is not wired.
f103-flash: $(FB)/lwauth.elf
	"$(PROG)" -c port=SWD mode=HOTPLUG -w $(FB)/lwauth.bin 0x08000000 -v -rst

f103-sizes:
	@$(MAKE) --no-print-directory f103 VARIANT=base
	@$(MAKE) --no-print-directory f103 VARIANT=gope
	@$(MAKE) --no-print-directory f103 VARIANT=braeken
	@$(MAKE) --no-print-directory f103 VARIANT=lihu CURVE=192
	@$(MAKE) --no-print-directory f103 VARIANT=lihu CURVE=256
	@$(MAKE) --no-print-directory f103 VARIANT=all CURVE=192
	@$(MAKE) --no-print-directory f103 VARIANT=all CURVE=256
	$(PY) tools/sizes.py "$(CROSS)size" build/f103 $(OPT) $(CLOCK) "$(KTAG)$(OTAG)" f103

clean:
	$(PY) -c "import shutil; shutil.rmtree('build', ignore_errors=True)"
