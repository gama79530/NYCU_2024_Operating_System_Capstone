ARMGNU ?= aarch64-linux-gnu

CC = $(ARMGNU)-gcc
LD = $(ARMGNU)-ld
OBJCOPY = $(ARMGNU)-objcopy

BUILD_DIR = build
SRC_DIR = src
INC_DIR = include
BIN_DIR = bin
BOOTLOADER_DIR = ../../BootLoader
INITRAMFS ?= $(BOOTLOADER_DIR)/bin/initramfs.cpio
DTB ?= $(BOOTLOADER_DIR)/bin/bcm2710-rpi-3-b.dtb

CFLAGS = -Wall -nostdlib -nostartfiles -ffreestanding -mgeneral-regs-only -I$(INC_DIR) -DPRINTF_LONG_SUPPORT
ASMFLAGS = -I$(INC_DIR)
LDFLAGS =
DEBUG_FLAGS = -g

.PHONY: all symbol-debug clean run qemu qemu-display qemu-asm debug-qemu gdb readelf

all: $(BIN_DIR)/kernel8.img

symbol-debug:
	@$(MAKE) -s clean
	@$(MAKE) all CFLAGS="$(CFLAGS) $(DEBUG_FLAGS)" ASMFLAGS="$(ASMFLAGS) $(DEBUG_FLAGS)" LDFLAGS="$(LDFLAGS) $(DEBUG_FLAGS)"


$(BUILD_DIR)/%_c.o: $(SRC_DIR)/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -MMD -c $< -o $@

$(BUILD_DIR)/%_s.o: $(SRC_DIR)/%.S
	@mkdir -p $(@D)
	$(CC) $(ASMFLAGS) -MMD -c $< -o $@

C_FILES = $(wildcard $(SRC_DIR)/*.c)
ASM_FILES = $(filter-out $(SRC_DIR)/linker.ld.S,$(wildcard $(SRC_DIR)/*.S))
OBJ_FILES = $(C_FILES:$(SRC_DIR)/%.c=$(BUILD_DIR)/%_c.o)
OBJ_FILES += $(ASM_FILES:$(SRC_DIR)/%.S=$(BUILD_DIR)/%_s.o)

DEP_FILES = $(OBJ_FILES:%.o=%.d)
-include $(DEP_FILES)

$(BUILD_DIR)/linker.ld: $(SRC_DIR)/linker.ld.S $(INC_DIR)/config.h $(INC_DIR)/arm_v8.h
	@mkdir -p $(@D)
	$(CC) -E -P -x c -I$(INC_DIR) $< -o $@

$(BIN_DIR)/kernel8.img: $(BUILD_DIR)/linker.ld $(OBJ_FILES)
	@mkdir -p $(@D)
	$(LD) $(LDFLAGS) -T $(BUILD_DIR)/linker.ld -o $(BUILD_DIR)/kernel8.elf $(OBJ_FILES) -Map=$(BUILD_DIR)/kernel8.map
	$(OBJCOPY) $(BUILD_DIR)/kernel8.elf -O binary $@

clean:
	rm -rf $(BUILD_DIR) $(BIN_DIR)

SERIAL_PORT = /dev/ttyUSB0
BAUD_RATE = 115200

run:
	sudo screen $(SERIAL_PORT) $(BAUD_RATE)

QEMU ?= qemu-system-aarch64
QEMU_INITRAMFS = -initrd $(INITRAMFS)
QEMU_DTB = -dtb $(DTB)
QEMU_FLAGS_QEMU = -M raspi3b -kernel $(BIN_DIR)/kernel8.img -display none -serial null -serial stdio $(QEMU_INITRAMFS) $(QEMU_DTB)
QEMU_FLAGS_QEMU_DISPLAY = -M raspi3b -kernel $(BIN_DIR)/kernel8.img -serial null -serial stdio $(QEMU_INITRAMFS) $(QEMU_DTB)
QEMU_FLAGS_QEMU_ASM = -M raspi3b -kernel $(BIN_DIR)/kernel8.img -display none -d in_asm $(QEMU_INITRAMFS) $(QEMU_DTB)
QEMU_FLAGS_DEBUG_QEMU = -M raspi3b -kernel $(BIN_DIR)/kernel8.img -serial null -serial stdio -display none -S -s $(QEMU_INITRAMFS) $(QEMU_DTB)

qemu: $(BIN_DIR)/kernel8.img
	@$(QEMU) $(QEMU_FLAGS_QEMU)

qemu-display: $(BIN_DIR)/kernel8.img
	@$(QEMU) $(QEMU_FLAGS_QEMU_DISPLAY)

qemu-asm: $(BIN_DIR)/kernel8.img
	@$(QEMU) $(QEMU_FLAGS_QEMU_ASM)

debug-qemu: $(BIN_DIR)/kernel8.img
	$(QEMU) $(QEMU_FLAGS_DEBUG_QEMU)

gdb:
	gdb-multiarch $(BUILD_DIR)/kernel8.elf

elf-header:
	$(ARMGNU)-readelf -h $(BUILD_DIR)/kernel8.elf

program-header:
	$(ARMGNU)-readelf -l $(BUILD_DIR)/kernel8.elf
