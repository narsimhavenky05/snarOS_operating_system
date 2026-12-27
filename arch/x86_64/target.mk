# Separate UEFI prototype; never compiles the i686 generic kernel or overwrites its image.
.DEFAULT_GOAL := all
BUILD ?= build/x86_64
CC64 ?= gcc
LD64 ?= ld
READELF64 ?= readelf
QEMU64 ?= qemu-system-x86_64
RAM ?= 256M
A64 := arch/x86_64
INCLUDES := -I$(A64)/include -I$(A64)/uefi
FLAGS64 := -m64 -march=x86-64 -std=gnu11 -ffreestanding -fpie -fvisibility=hidden \
    -fno-stack-protector -fno-asynchronous-unwind-tables -fno-unwind-tables \
    -fno-ident -fno-builtin -fno-tree-loop-distribute-patterns -mno-red-zone \
    -mgeneral-regs-only -Wall -Wextra -Werror -Os $(INCLUDES) -MMD -MP
ASFLAGS64 := -m64 -fno-ident -fpie -mno-red-zone
K64_C := $(A64)/kernel/kernel64.c $(A64)/kernel/boot64_validate.c
K64_O := $(patsubst $(A64)/%.c,$(BUILD)/%.o,$(K64_C)) $(BUILD)/kernel/entry.o
U64_C := $(A64)/uefi/loader.c $(A64)/uefi/elf64_load.c $(A64)/uefi/exit_boot.c
U64_O := $(patsubst $(A64)/%.c,$(BUILD)/%.o,$(U64_C)) $(BUILD)/uefi/handoff.o $(BUILD)/uefi/embed.o $(BUILD)/kernel/boot64_validate.o
EFI := $(BUILD)/esp/EFI/BOOT/BOOTX64.EFI
IMAGE := $(BUILD)/snarOS-uefi.img
.PHONY: all binaries image audit host-test regression run info clean rebuild
all: image
binaries: $(EFI)
image: $(IMAGE)
$(BUILD)/%.o: $(A64)/%.c Makefile $(A64)/target.mk
	mkdir -p $(@D)
	$(CC64) $(FLAGS64) -c $< -o $@
$(BUILD)/%.o: $(A64)/%.S Makefile $(A64)/target.mk
	mkdir -p $(@D)
	$(CC64) $(ASFLAGS64) -c $< -o $@
$(BUILD)/kernel64.elf: $(K64_O) $(A64)/kernel/linker64.ld Makefile $(A64)/target.mk
	$(LD64) -m elf_x86_64 -nostdlib -z noexecstack -z max-page-size=4096 --no-undefined -T $(A64)/kernel/linker64.ld -o $@ $(K64_O)
$(BUILD)/uefi/embed.o: $(A64)/uefi/embed.S $(BUILD)/kernel64.elf Makefile $(A64)/target.mk
	mkdir -p $(@D)
	$(CC64) $(ASFLAGS64) -DKERNEL_ELF_PATH='"$(abspath $(BUILD)/kernel64.elf)"' -c $< -o $@
$(EFI): $(U64_O) Makefile $(A64)/target.mk
	mkdir -p $(@D)
	$(LD64) -m i386pep --subsystem 10 --entry efi_main --image-base 0x400000 --enable-reloc-section --no-insert-timestamp --no-undefined -o $@ $(U64_O)
	python3 scripts/phase18-audit.py $(BUILD)
$(IMAGE): $(EFI) scripts/phase18-image.sh
	bash scripts/phase18-image.sh $(EFI) $@
audit: binaries
	python3 scripts/phase18-audit.py $(BUILD)
host-test: binaries
	bash scripts/phase18-host-test.sh $(BUILD)
regression: all audit host-test
	QEMU64="$(QEMU64)" python3 scripts/phase18-qemu.py --test $(BUILD)
run: all
	QEMU64="$(QEMU64)" python3 scripts/phase18-qemu.py --run $(BUILD) --ram $(RAM)
info: all
	@stat -c '%n : %s bytes' $(BUILD)/kernel64.elf $(EFI) $(IMAGE)
	@$(READELF64) -h $(BUILD)/kernel64.elf | grep -E 'Class:|Machine:|Entry point'
clean:
	rm -rf -- $(BUILD)
rebuild:
	$(MAKE) ARCH=x86_64 BUILD=$(BUILD) clean
	$(MAKE) ARCH=x86_64 BUILD=$(BUILD) all
-include $(K64_O:.o=.d) $(U64_O:.o=.d)
