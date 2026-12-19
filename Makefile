AS = nasm
CC = i686-elf-gcc
LD = i686-elf-ld
OBJCOPY = i686-elf-objcopy

EXCEPTION_TEST ?= 0

CFLAGS = -m32 \
         -std=gnu11 \
         -ffreestanding \
         -fno-pie \
         -fno-pic \
         -fno-stack-protector \
         -fno-asynchronous-unwind-tables \
         -fno-unwind-tables \
         -Wall \
         -Wextra \
         -Os \
         -MMD \
         -MP \
         -DSNAROS_EXCEPTION_TEST=$(EXCEPTION_TEST)

LDFLAGS = -m elf_i386 -T linker.ld -z noexecstack

BUILD = build

C_SOURCES = $(wildcard kernel/*.c)
C_OBJECTS = $(patsubst kernel/%.c,$(BUILD)/%.o,$(C_SOURCES))
ASM_SOURCES = $(filter-out kernel/entry.asm,$(wildcard kernel/*.asm))
ASM_OBJECTS = $(patsubst kernel/%.asm,$(BUILD)/%.o,$(ASM_SOURCES))

KERNEL_OBJECTS = $(BUILD)/entry.o $(ASM_OBJECTS) $(C_OBJECTS)
DEPENDENCIES = $(C_OBJECTS:.o=.d)

.PHONY: all run clean rebuild info test-ud test-de test-gp

all: $(BUILD)/snarOS.img

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/entry.o: kernel/entry.asm Makefile | $(BUILD)
	$(AS) -f elf32 $< -o $@

$(BUILD)/%.o: kernel/%.asm Makefile | $(BUILD)
	$(AS) -f elf32 $< -o $@

$(BUILD)/%.o: kernel/%.c Makefile | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/kernel.elf: $(KERNEL_OBJECTS) linker.ld Makefile
	$(LD) $(LDFLAGS) -o $@ $(KERNEL_OBJECTS)

$(BUILD)/kernel.bin: $(BUILD)/kernel.elf
	$(OBJCOPY) -O binary $< $@

$(BUILD)/boot.bin: boot/boot.asm $(BUILD)/kernel.bin Makefile
	@set -e; \
	KERNEL_SIZE=$$(stat -c%s $(BUILD)/kernel.bin); \
	KERNEL_SECTORS=$$(( (KERNEL_SIZE + 511) / 512 )); \
	if [ $$KERNEL_SECTORS -lt 1 ] || [ $$KERNEL_SECTORS -gt 54 ]; then \
	    echo "ERROR: Kernel exceeds bootloader capacity"; \
	    exit 1; \
	fi; \
	echo "Building bootloader for $$KERNEL_SECTORS kernel sectors..."; \
	$(AS) -f bin -dKERNEL_SECTORS=$$KERNEL_SECTORS boot/boot.asm -o $@; \
	test "$$(stat -c%s $@)" -eq 512

$(BUILD)/snarOS.img: $(BUILD)/boot.bin $(BUILD)/kernel.bin
	@set -e; \
	KERNEL_SIZE=$$(stat -c%s $(BUILD)/kernel.bin); \
	KERNEL_SECTORS=$$(( (KERNEL_SIZE + 511) / 512 )); \
	IMAGE_SECTORS=$$(( KERNEL_SECTORS + 1 )); \
	echo "Kernel size: $$KERNEL_SIZE bytes"; \
	echo "Kernel sectors: $$KERNEL_SECTORS"; \
	echo "Image sectors: $$IMAGE_SECTORS"; \
	dd if=/dev/zero of=$@ bs=512 count=$$IMAGE_SECTORS status=none; \
	dd if=$(BUILD)/boot.bin of=$@ bs=512 seek=0 conv=notrunc status=none; \
	dd if=$(BUILD)/kernel.bin of=$@ bs=512 seek=1 conv=notrunc status=none; \
	echo "snarOS image built successfully."

run: $(BUILD)/snarOS.img
	qemu-system-i386 -no-reboot -drive format=raw,file=$(BUILD)/snarOS.img,if=ide

info: $(BUILD)/snarOS.img
	@echo "===== snarOS Build Information ====="
	@stat -c '%n : %s bytes' $(BUILD)/boot.bin
	@stat -c '%n : %s bytes' $(BUILD)/kernel.bin
	@stat -c '%n : %s bytes' $(BUILD)/kernel.elf
	@stat -c '%n : %s bytes' $(BUILD)/snarOS.img

test-ud:
	$(MAKE) run BUILD=build/test-ud EXCEPTION_TEST=1

test-de:
	$(MAKE) run BUILD=build/test-de EXCEPTION_TEST=2

test-gp:
	$(MAKE) run BUILD=build/test-gp EXCEPTION_TEST=3

clean:
	rm -rf $(BUILD)

rebuild:
	$(MAKE) clean
	$(MAKE) all

-include $(DEPENDENCIES)
