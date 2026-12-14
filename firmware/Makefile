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
PX4_DIR ?= ../vendor/PX4-Autopilot
NAMES := px4_delta px4_stream startup board clocks peripherals memory_phy buses can esc analog sdram fixture ros tasks list queue heap_4 port portasm
NAMES += usb aux_uart tusb usbd usbd_control tusb_fifo cdc_device dcd_rusb2 rusb2_common
OBJECTS := $(addprefix $(BUILD)/,$(addsuffix .o,$(NAMES)))
ELF := $(BUILD)/ra8t2.elf
.PHONY: all
all: $(ELF) $(BUILD)/ra8t2.hex
$(BUILD):
	mkdir -p $@
$(BUILD)/px4_delta.o: px4_delta.cpp | $(BUILD)
	arm-none-eabi-g++ $(ARCH) -Os -g -std=gnu++17 -DNDEBUG -fno-exceptions -fno-rtti -fno-threadsafe-statics -ffunction-sections -fdata-sections -MMD -MP -I. -I$(PX4_DIR)/src -I$(PX4_DIR)/src/lib -I$(PX4_DIR)/src/lib/matrix -c $< -o $@
$(BUILD)/%.o: %.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
$(BUILD)/libmicroros.a: $(ROS)/cortex-m3/libmicroros.a | $(BUILD)
	arm-none-eabi-objcopy --redefine-sym clock_gettime=uros_clock_gettime32 $< $@
$(ELF): $(OBJECTS) memory.ld $(BUILD)/libmicroros.a
	$(CC) $(ARCH) -nostartfiles --specs=nosys.specs -T memory.ld -Wl,--gc-sections,-Map,$(BUILD)/ra8t2.map $(OBJECTS) -Wl,--start-group $(BUILD)/libmicroros.a -lc -lm -lgcc -lnosys -Wl,--end-group -o $@
	arm-none-eabi-size $@
$(BUILD)/ra8t2.hex: $(ELF)
	arm-none-eabi-objcopy -O ihex $< $@
-include $(OBJECTS:.o=.d)
