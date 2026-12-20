ASM=nasm
CC=gcc
CC16=open-watcom.owcc
LD16=open-watcom.owcc
ISO_TOOL?=xorrisofs
SRC_DIR=src
TOOLS_DIR=tools
BUILD_DIR=build
ISO_DIR=$(BUILD_DIR)/iso
VER ?= 1.5.1

.PHONY: all floppy_image iso kernel bootloader clean always tools_fat

all: floppy_image iso tools_fat $(BUILD_DIR)/fat32.img $(BUILD_DIR)/fat32_$(VER).vdi

#floppeh
floppy_image: $(BUILD_DIR)/main_floppy.img

$(BUILD_DIR)/main_floppy.img: bootloader kernel
	dd if=/dev/zero of=$(BUILD_DIR)/main_floppy.img bs=512 count=2880
	mkfs.fat -F 12 -n "NBOS" $(BUILD_DIR)/main_floppy.img
	dd if=$(BUILD_DIR)/stage1.bin of=$(BUILD_DIR)/main_floppy.img conv=notrunc
	mcopy -i $(BUILD_DIR)/main_floppy.img $(BUILD_DIR)/stage2.bin "::STAGE2.BIN"
	mcopy -i $(BUILD_DIR)/main_floppy.img $(BUILD_DIR)/kernel.bin "::KERNEL.BIN"
	mcopy -i $(BUILD_DIR)/main_floppy.img test.txt "::TEST.TXT"

#iso
iso: $(BUILD_DIR)/aphelionos.iso

$(BUILD_DIR)/aphelionos.iso: $(BUILD_DIR)/main_floppy.img
	mkdir -p $(ISO_DIR)
	cp $(BUILD_DIR)/main_floppy.img $(ISO_DIR)/main_floppy.img
	$(ISO_TOOL) -quiet -b main_floppy.img -o $(BUILD_DIR)/aphelionos.iso $(ISO_DIR)

#bootcocker
bootloader: stage1 stage2

stage1: $(BUILD_DIR)/stage1.bin

$(BUILD_DIR)/stage1.bin: always
	$(MAKE) -C $(SRC_DIR)/bootloader/stage1 BUILD_DIR=$(abspath $(BUILD_DIR))

stage2: $(BUILD_DIR)/stage2.bin

$(BUILD_DIR)/stage2.bin: always
	$(MAKE) -C $(SRC_DIR)/bootloader/stage2 BUILD_DIR=$(abspath $(BUILD_DIR))

#shittel
kernel: $(BUILD_DIR)/kernel.bin

$(BUILD_DIR)/kernel.bin: always
	$(MAKE) -C $(SRC_DIR)/pluto BUILD_DIR=$(abspath $(BUILD_DIR))

#lean
tools_fat: $(BUILD_DIR)/tools/fat
$(BUILD_DIR)/tools/fat: always $(TOOLS_DIR)/fat/fat.c
	mkdir -p $(BUILD_DIR)/tools
	$(CC) -g -o $(BUILD_DIR)/tools/fat $(TOOLS_DIR)/fat/fat.c

#fat32
$(BUILD_DIR)/fat32.img:
	dd if=/dev/zero of=$(BUILD_DIR)/fat32.img bs=1M count=64
	mkfs.fat -F 32 -n "DATA" $(BUILD_DIR)/fat32.img

#vbox wrapper
$(BUILD_DIR)/fat32_$(VER).vdi: $(BUILD_DIR)/fat32.img
	@if [ ! -f $(abspath $(BUILD_DIR)/fat32_$(VER).vdi) ]; then \
		if command -v VBoxManage >/dev/null 2>&1; then \
			echo "Creating VirtualBox VDI for version $(VER)..."; \
			VBoxManage convertfromraw $(abspath $(BUILD_DIR)/fat32.img) $(abspath $(BUILD_DIR)/fat32_$(VER).vdi) --format VDI; \
		else \
			echo "VBoxManage not found, skipping fat32_$(VER).vdi"; \
		fi \
	fi

always:
	mkdir -p $(BUILD_DIR)

clean:
	$(MAKE) -C $(SRC_DIR)/bootloader/stage1 BUILD_DIR=$(abspath $(BUILD_DIR)) clean
	$(MAKE) -C $(SRC_DIR)/bootloader/stage2 BUILD_DIR=$(abspath $(BUILD_DIR)) clean
	$(MAKE) -C $(SRC_DIR)/pluto BUILD_DIR=$(abspath $(BUILD_DIR)) clean
	rm -rf $(BUILD_DIR)/*
