ARCH ?= x86_64
ifeq ($(ARCH),x86_64)
include arch/x86_64/target.mk
else
ifneq ($(ARCH),i686)
$(error Unsupported ARCH=$(ARCH); choose i686 or x86_64)
endif
ARCH_DIR := arch/$(ARCH)
include $(ARCH_DIR)/target.mk

EXCEPTION_TEST ?= 0
RAM ?= 128M
STRICT ?= 0

CFLAGS = $(ARCH_CFLAGS) $(ARCH_CPPFLAGS) \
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

ifeq ($(STRICT),1)
CFLAGS += -Werror
endif

LDFLAGS = $(ARCH_LDFLAGS)

BUILD = build

C_SOURCES = $(wildcard kernel/*.c) $(wildcard $(ARCH_DIR)/*.c)
# Different directories have different object paths; no name collisions.
C_OBJECTS = $(patsubst %.c,$(BUILD)/%.o,$(C_SOURCES))
ARCH_ASM_OBJECTS = $(BUILD)/$(ARCH_DIR)/entry.o $(BUILD)/$(ARCH_DIR)/isr.o $(BUILD)/$(ARCH_DIR)/context.o
KERNEL_OBJECTS = $(ARCH_ASM_OBJECTS) $(C_OBJECTS)
DEPENDENCIES = $(C_OBJECTS:.o=.d)

.PHONY: arch-check all run clean rebuild info audit host-test regression test-ud test-de test-gp test-pf test-wp test-guard

all: $(BUILD)/snarOS.img

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/$(ARCH_DIR)/%.o: $(ARCH_DIR)/%.asm Makefile $(ARCH_DIR)/target.mk | $(BUILD)
	mkdir -p $(@D)
	$(AS) -f $(ARCH_NASM_FORMAT) $< -o $@

$(BUILD)/$(ARCH_DIR)/%.o: $(ARCH_DIR)/%.s Makefile $(ARCH_DIR)/target.mk | $(BUILD)
	mkdir -p $(@D)
	$(GAS) $(ARCH_GAS_FLAGS) $< -o $@

$(BUILD)/%.o: %.c Makefile $(ARCH_DIR)/target.mk | $(BUILD)
	mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/kernel.elf: $(KERNEL_OBJECTS) linker.ld Makefile $(ARCH_DIR)/target.mk
	$(LD) $(LDFLAGS) -o $@ $(KERNEL_OBJECTS)

$(BUILD)/kernel.bin: $(BUILD)/kernel.elf
	$(OBJCOPY) -O binary $< $@

$(BUILD)/boot.bin: boot/boot.s boot/layout.inc Makefile | $(BUILD)
	$(GAS) $(ARCH_GAS_FLAGS) boot/boot.s -o $(BUILD)/boot-stage1.o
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
	$(GAS) $(ARCH_GAS_FLAGS) --defsym KERNEL_SECTORS=$$KERNEL_SECTORS boot/stage2.s -o $(BUILD)/boot-stage2.o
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
	$(ARCH_QEMU) -m $(RAM) -no-reboot -serial file:$(BUILD)/serial.log -drive format=raw,file=$(BUILD)/snarOS.img,if=ide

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

arch-check:
	python3 scripts/phase17-arch-check.py

endif # x86_64 target selection
