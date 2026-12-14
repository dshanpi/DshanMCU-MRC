ROOT := ..
USB := $(ROOT)/vendor/tinyusb/src
BUILD := $(ROOT)/build
KERNEL := $(ROOT)/vendor/kernel
PORT := $(KERNEL)/portable/GCC/ARM_CM85_NTZ/non_secure
ROS := $(ROOT)/vendor/microros_arduino/src
DEVICE := $(ROOT)/vendor/fsp/ra/fsp/src/bsp/cmsis/Device/RENESAS/Include
CC := arm-none-eabi-gcc
ARCH := -mcpu=cortex-m85 -mthumb -mfloat-abi=soft
INCLUDES := -I. -I$(KERNEL)/include -I$(PORT) -I$(DEVICE) -I$(ROOT)/vendor/cmsis/CMSIS/Core/Include -I$(ROS)
CFLAGS := $(ARCH) $(INCLUDES) -I$(USB) -std=gnu11 -Og -g3 -ffunction-sections -fdata-sections -Wall -Wextra -MMD -MP
VPATH := .:$(KERNEL):$(PORT):$(KERNEL)/portable/MemMang:$(USB):$(USB)/device:$(USB)/common:$(USB)/class/cdc:$(USB)/portable/renesas/rusb2
NAMES := startup board clocks peripherals tasks list queue heap_4 port portasm
OBJECTS := $(addprefix $(BUILD)/,$(addsuffix .o,$(NAMES)))
ELF := $(BUILD)/ra8t2.elf
.PHONY: all
all: $(ELF) $(BUILD)/ra8t2.hex
$(BUILD):
	mkdir -p $@
$(BUILD)/%.o: %.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
$(BUILD)/secondary.elf: secondary.c ipc.h secondary.ld | $(BUILD)
	$(CC) -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -nostdlib -O2 -g -T secondary.ld secondary.c -o $@
$(BUILD)/secondary.o: $(BUILD)/secondary.elf
	arm-none-eabi-objcopy -O binary $< $(BUILD)/secondary.bin
	arm-none-eabi-objcopy -I binary -O elf32-littlearm -B arm --rename-section .data=.secondary,load,alloc,readonly,data,contents $(BUILD)/secondary.bin $@
$(ELF): $(OBJECTS) memory.ld $(BUILD)/secondary.o
	$(CC) $(ARCH) -nostartfiles --specs=nosys.specs -T memory.ld -Wl,--gc-sections,-Map,$(BUILD)/ra8t2.map $(OBJECTS) $(BUILD)/secondary.o -Wl,--start-group -lc -lm -lgcc -lnosys -Wl,--end-group -o $@
	arm-none-eabi-size $@
$(BUILD)/ra8t2.hex: $(ELF)
	arm-none-eabi-objcopy -O ihex $< $@
-include $(OBJECTS:.o=.d)
