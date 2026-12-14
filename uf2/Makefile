F := ../firmware
V := ../vendor
U := $(V)/tinyusb/src
K := $(V)/kernel
B := ../build
P := $(K)/portable/GCC/ARM_CM85_NTZ/non_secure
CC := arm-none-eabi-gcc
ARCH := -mcpu=cortex-m85 -mthumb -mfloat-abi=soft
FLAGS := $(ARCH) -DMRC_BOOT -I$(F) -I$(K)/include -I$(P) -I$(V)/cmsis/CMSIS/Core/Include -I$(U) -I$(V)/fsp/ra/fsp/src/bsp/cmsis/Device/RENESAS/Include
VPATH := .:$(F):$(U):$(U)/device:$(U)/common:$(U)/class/msc:$(U)/portable/renesas/rusb2
OBJECTS := $(addprefix $(B)/boot/,$(addsuffix .o,loader disk board clocks tusb usbd usbd_control tusb_fifo msc_device dcd_rusb2 rusb2_common))
.PHONY: all app
all: $(B)/ra8t2.hex app
app: $(B)/app.ld
	$(MAKE) -C $(F) BUILD=../build/app LINKER=../build/app.ld
	arm-none-eabi-objcopy -O binary --gap-fill 0xff $(B)/app/ra8t2.elf $(B)/app.bin
	python3 pack.py $(B)/app.bin $(B)/MRC.UF2
$(B)/app.ld: $(F)/memory.ld
	mkdir -p $(B)
	sed 's/0x02000000, LENGTH = 512K/0x02010000, LENGTH = 384K/' $< > $@
$(B)/boot.ld: $(F)/memory.ld
	mkdir -p $(B)
	sed 's/0x02000000, LENGTH = 512K/0x02000000, LENGTH = 62K/' $< > $@
$(B)/boot/%.o: %.c
	mkdir -p $(B)/boot
	$(CC) $(FLAGS) -Os -g -Wall -Wextra -ffunction-sections -fdata-sections -std=gnu11 -MMD -MP -c $< -o $@
$(B)/ra8t2.elf: $(OBJECTS) $(B)/boot.ld
	$(CC) $(ARCH) -nostartfiles --specs=nosys.specs -Wl,--gc-sections -T $(B)/boot.ld $(OBJECTS) -o $@
	arm-none-eabi-size $@
$(B)/ra8t2.hex: $(B)/ra8t2.elf
	arm-none-eabi-objcopy -O ihex $< $@
-include $(OBJECTS:.o=.d)
