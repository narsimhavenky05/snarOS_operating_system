AS = nasm
GAS = i686-elf-as
CC = i686-elf-gcc
LD = i686-elf-ld
OBJCOPY = i686-elf-objcopy

EXCEPTION_TEST ?= 0
RAM ?= 128M
STRICT ?= 0

CFLAGS = -m32 \
         -std=gnu11 \
         -ffreestanding \
         -mno-80387 -mno-mmx -mno-sse -mno-sse2 \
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

ifeq ($(STRICT),1)
CFLAGS += -Werror
endif

LDFLAGS = -m elf_i386 -T linker.ld -z noexecstack

BUILD = build

C_SOURCES = $(wildcard kernel/*.c)
C_OBJECTS = $(patsubst kernel/%.c,$(BUILD)/%.o,$(C_SOURCES))
ASM_SOURCES = $(filter-out kernel/entry.asm,$(wildcard kernel/*.asm))
ASM_OBJECTS = $(patsubst kernel/%.asm,$(BUILD)/%.o,$(ASM_SOURCES))

GAS_SOURCES = $(wildcard kernel/*.s)
GAS_OBJECTS = $(patsubst kernel/%.s,$(BUILD)/%.o,$(GAS_SOURCES))

KERNEL_OBJECTS = $(BUILD)/entry.o $(ASM_OBJECTS) $(GAS_OBJECTS) $(C_OBJECTS)
DEPENDENCIES = $(C_OBJECTS:.o=.d)

.PHONY: all run clean rebuild info audit host-test regression test-ud test-de test-gp test-pf test-wp test-guard

all: $(BUILD)/snarOS.img

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/entry.o: kernel/entry.asm Makefile | $(BUILD)
	$(AS) -f elf32 $< -o $@

$(BUILD)/%.o: kernel/%.asm Makefile | $(BUILD)
	$(AS) -f elf32 $< -o $@

$(BUILD)/%.o: kernel/%.s Makefile | $(BUILD)
	$(GAS) --32 --divide $< -o $@

$(BUILD)/%.o: kernel/%.c Makefile | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/kernel.elf: $(KERNEL_OBJECTS) linker.ld Makefile
	$(LD) $(LDFLAGS) -o $@ $(KERNEL_OBJECTS)

$(BUILD)/kernel.bin: $(BUILD)/kernel.elf
	$(OBJCOPY) -O binary $< $@

$(BUILD)/boot.bin: boot/boot.s boot/layout.inc Makefile | $(BUILD)
	$(GAS) --32 --divide boot/boot.s -o $(BUILD)/boot-stage1.o
	$(LD) -m elf_i386 -Ttext 0x7C00 -e _start --oformat binary -o $@ $(BUILD)/boot-stage1.o
	test "$$(stat -c%s $@)" -eq 512

$(BUILD)/stage2.bin: boot/stage2.s boot/layout.inc $(BUILD)/kernel.bin Makefile
	@set -e; \
	KERNEL_SIZE=$$(stat -c%s $(BUILD)/kernel.bin); \
	KERNEL_SECTORS=$$(( (KERNEL_SIZE + 511) / 512 )); \
	if [ $$KERNEL_SECTORS -lt 1 ] || [ $$KERNEL_SECTORS -gt 896 ]; then \
	    echo "ERROR: Kernel exceeds stage 2 load window"; \
	    exit 1; \
	fi; \
	echo "Building stage 2 for $$KERNEL_SECTORS kernel sectors..."; \
	$(GAS) --32 --divide --defsym KERNEL_SECTORS=$$KERNEL_SECTORS boot/stage2.s -o $(BUILD)/boot-stage2.o
	$(LD) -m elf_i386 -Ttext 0x8000 -e _start --oformat binary -o $@ $(BUILD)/boot-stage2.o
	test "$$(stat -c%s $@)" -eq 2048

$(BUILD)/snarOS.img: $(BUILD)/boot.bin $(BUILD)/stage2.bin $(BUILD)/kernel.bin
	@set -e; \
	KERNEL_SIZE=$$(stat -c%s $(BUILD)/kernel.bin); \
	KERNEL_SECTORS=$$(( (KERNEL_SIZE + 511) / 512 )); \
	IMAGE_SECTORS=$$(( KERNEL_SECTORS + 5 )); \
	echo "Kernel size: $$KERNEL_SIZE bytes"; \
	echo "Kernel sectors: $$KERNEL_SECTORS"; \
	echo "Image sectors: $$IMAGE_SECTORS"; \
	dd if=/dev/zero of=$@ bs=512 count=$$IMAGE_SECTORS status=none; \
	dd if=$(BUILD)/boot.bin of=$@ bs=512 seek=0 conv=notrunc status=none; \
	dd if=$(BUILD)/stage2.bin of=$@ bs=512 seek=1 conv=notrunc status=none; \
	dd if=$(BUILD)/kernel.bin of=$@ bs=512 seek=5 conv=notrunc status=none; \
	echo "snarOS image built successfully."

run: $(BUILD)/snarOS.img
	qemu-system-i386 -m $(RAM) -no-reboot -serial file:$(BUILD)/serial.log -drive format=raw,file=$(BUILD)/snarOS.img,if=ide

info: $(BUILD)/snarOS.img
	@echo "===== snarOS Build Information ====="
	@stat -c '%n : %s bytes' $(BUILD)/boot.bin
	@stat -c '%n : %s bytes' $(BUILD)/stage2.bin
	@stat -c '%n : %s bytes' $(BUILD)/kernel.bin
	@stat -c '%n : %s bytes' $(BUILD)/kernel.elf
	@stat -c '%n : %s bytes' $(BUILD)/snarOS.img

test-ud:
	$(MAKE) run BUILD=build/test-ud EXCEPTION_TEST=1

test-de:
	$(MAKE) run BUILD=build/test-de EXCEPTION_TEST=2

test-gp:
	$(MAKE) run BUILD=build/test-gp EXCEPTION_TEST=3

test-pf:
	$(MAKE) run BUILD=build/test-pf EXCEPTION_TEST=4

test-wp:
	$(MAKE) run BUILD=build/test-wp EXCEPTION_TEST=5

test-guard:
	$(MAKE) run BUILD=build/test-guard EXCEPTION_TEST=6

clean:
	rm -rf $(BUILD)

rebuild:
	$(MAKE) clean
	$(MAKE) all

-include $(DEPENDENCIES)

# Verification is separate from the interactive run target.
audit: $(BUILD)/snarOS.img
	python3 scripts/phase16-audit.py "$(BUILD)"

host-test:
	bash scripts/phase16-host-tests.sh

regression:
	bash scripts/phase16-regression.sh
