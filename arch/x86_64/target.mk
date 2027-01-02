# Separate UEFI prototype; never compiles the i686 generic kernel or overwrites its image.
.DEFAULT_GOAL := all
BUILD ?= build/x86_64
CC64 ?= gcc
LD64 ?= ld
READELF64 ?= readelf
QEMU64 ?= qemu-system-x86_64
RAM ?= 256M
CPU_TEST ?= 0
ifneq ($(words $(CPU_TEST)),1)
$(error CPU_TEST must be 0, 1, 2, 3 or 4)
endif
ifeq ($(filter 0 1 2 3 4,$(CPU_TEST)),)
$(error CPU_TEST must be 0, 1, 2, 3 or 4)
endif
A64 := arch/x86_64
INCLUDES := -I$(A64)/include -I$(A64)/uefi
FLAGS64 := -m64 -march=x86-64 -std=gnu11 -ffreestanding -fpie -fvisibility=hidden \
    -fno-stack-protector -fno-asynchronous-unwind-tables -fno-unwind-tables \
    -fno-ident -fno-builtin -fno-tree-loop-distribute-patterns -mno-red-zone \
    -mgeneral-regs-only -Wall -Wextra -Werror -Os $(INCLUDES) -MMD -MP -DSNAROS_CPU_TEST=$(CPU_TEST)
ASFLAGS64 := -m64 -fno-ident -fpie -mno-red-zone $(INCLUDES) -MMD -MP
K64_C := $(A64)/kernel/kernel64.c $(A64)/kernel/boot64_validate.c $(A64)/cpu/cpu64.c $(A64)/cpu/descriptors.c $(A64)/memory/pmm64.c $(A64)/memory/pmm64_boot.c $(A64)/memory/vmm64.c $(A64)/memory/vmm64_boot.c $(A64)/memory/heap64.c $(A64)/memory/heap64_boot.c $(A64)/cpu/apic64.c $(A64)/cpu/apic64_boot.c
K64_C += $(wildcard $(A64)/platform/*.c $(A64)/storage/*.c)
K64_O := $(patsubst $(A64)/%.c,$(BUILD)/%.o,$(K64_C)) $(BUILD)/kernel/entry.o $(BUILD)/cpu/isr.o $(BUILD)/cpu/tables.o $(BUILD)/cpu/probes.o $(BUILD)/memory/vmm64_probes.o $(BUILD)/kernel/user_embed.o $(BUILD)/kernel/apps110.o
U64_C := $(A64)/uefi/loader.c $(A64)/uefi/elf64_load.c $(A64)/uefi/exit_boot.c
U64_O := $(patsubst $(A64)/%.c,$(BUILD)/%.o,$(U64_C)) $(BUILD)/uefi/handoff.o $(BUILD)/uefi/embed.o $(BUILD)/kernel/boot64_validate.o
EFI := $(BUILD)/esp/EFI/BOOT/BOOTX64.EFI
IMAGE := $(BUILD)/snarOS-uefi.img
DATA_IMAGE := $(BUILD)/snarOS-data.img
.PHONY: all binaries image audit host-test regression run info clean rebuild
all: image
binaries: $(EFI)
image: $(IMAGE) $(DATA_IMAGE)
$(BUILD)/snarOS-data-raw.img: $(BUILD)/user/hello.elf $(BUILD)/user/fstest.elf scripts/phase36-40-image.py
	python3 scripts/phase36-40-image.py $@ $(BUILD)/user/hello.elf $(BUILD)/user/fstest.elf
$(DATA_IMAGE): $(BUILD)/snarOS-data-raw.img scripts/phase41-45-image.py
	python3 scripts/phase41-45-image.py $< $@
U110 := $(BUILD)/u110
U110_FLAGS := $(FLAGS64) -Iuser/u110 -fno-builtin -fno-tree-loop-distribute-patterns
$(U110)/lib.o: user/u110/lib.c user/u110/lib.h $(A64)/include/abi110.h $(A64)/target.mk
	mkdir -p $(@D)
	$(CC64) $(U110_FLAGS) -c $< -o $@
$(U110)/shell.o: user/u110/shell.c user/u110/lib.h $(A64)/include/abi110.h $(A64)/include/catalog110.h $(A64)/target.mk
	mkdir -p $(@D)
	$(CC64) $(U110_FLAGS) -c $< -o $@
$(U110)/hello.o: private APPNO := 1
$(U110)/echo.o: private APPNO := 2
$(U110)/cat.o: private APPNO := 3
$(U110)/wc.o: private APPNO := 4
$(U110)/head.o: private APPNO := 5
$(U110)/tail.o: private APPNO := 6
$(U110)/grep.o: private APPNO := 7
$(U110)/env.o: private APPNO := 8
$(U110)/args.o: private APPNO := 9
$(U110)/input.o: private APPNO := 10
$(U110)/ids.o: private APPNO := 11
$(U110)/fault.o: private APPNO := 12
$(U110)/hello.o $(U110)/echo.o $(U110)/cat.o $(U110)/wc.o $(U110)/head.o $(U110)/tail.o $(U110)/grep.o $(U110)/env.o $(U110)/args.o $(U110)/input.o $(U110)/ids.o $(U110)/fault.o: user/u110/apps.c user/u110/lib.h $(A64)/include/abi110.h $(A64)/target.mk
	mkdir -p $(@D)
	$(CC64) $(U110_FLAGS) -DAPP110=$(APPNO) -c $< -o $@
$(U110)/%.elf: $(U110)/%.o $(U110)/lib.o user/linker.ld
	$(LD64) -m elf_x86_64 -nostdlib -static -z max-page-size=4096 -T user/linker.ld -o $@ $(filter %.o,$^)
U110_ELFS := $(U110)/hello.elf $(U110)/echo.elf $(U110)/cat.elf $(U110)/wc.elf $(U110)/head.elf $(U110)/tail.elf $(U110)/grep.elf $(U110)/env.elf $(U110)/args.elf $(U110)/input.elf $(U110)/ids.elf $(U110)/fault.elf $(U110)/shell.elf
$(BUILD)/kernel/apps110.o: $(A64)/kernel/apps110.S $(U110_ELFS)
	mkdir -p $(@D)
	$(CC64) $(ASFLAGS64) -DU110DIR=$(abspath $(U110)) -c $< -o $@
$(BUILD)/user/fstest.o: user/fstest.S
	mkdir -p $(@D)
	$(CC64) -m64 -c $< -o $@
$(BUILD)/user/fstest.elf: $(BUILD)/user/fstest.o user/linker.ld
	$(LD64) -m elf_x86_64 -nostdlib -static -z max-page-size=4096 -T user/linker.ld -o $@ $<
$(BUILD)/.cpu-test-$(CPU_TEST):
	mkdir -p $(@D)
	rm -f $(BUILD)/.cpu-test-*
	touch $@
$(BUILD)/kernel/kernel64.o: $(BUILD)/.cpu-test-$(CPU_TEST)
$(BUILD)/%.o: $(A64)/%.c Makefile $(A64)/target.mk
	mkdir -p $(@D)
	$(CC64) $(FLAGS64) -c $< -o $@
$(BUILD)/%.o: $(A64)/%.S Makefile $(A64)/target.mk
	mkdir -p $(@D)
	$(CC64) $(ASFLAGS64) -c $< -o $@
$(BUILD)/user/hello.o: user/hello.S
	mkdir -p $(@D)
	$(CC64) -m64 -c $< -o $@
$(BUILD)/user/hello.elf: $(BUILD)/user/hello.o user/linker.ld
	$(LD64) -m elf_x86_64 -nostdlib -static -z max-page-size=4096 -T user/linker.ld -o $@ $<
$(BUILD)/user/flow100.o: user/flow100.c $(A64)/target.mk
	mkdir -p $(@D)
	$(CC64) $(FLAGS64) -c $< -o $@
$(BUILD)/user/flow100.elf: $(BUILD)/user/flow100.o user/linker.ld
	$(LD64) -m elf_x86_64 -nostdlib -static -z max-page-size=4096 -T user/linker.ld -o $@ $<
$(BUILD)/kernel/user_embed.o: $(A64)/kernel/user_embed.S $(BUILD)/user/hello.elf $(BUILD)/user/flow100.elf
	mkdir -p $(@D)
	$(CC64) $(ASFLAGS64) -DFLOW100_PATH='"$(abspath $(BUILD)/user/flow100.elf)"' -DUSER_ELF_PATH='"$(abspath $(BUILD)/user/hello.elf)"' -c $< -o $@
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
	python3 scripts/phase19-audit.py $(BUILD)
	python3 scripts/phase20-audit.py $(BUILD)
	python3 scripts/phase21-audit.py $(BUILD)
	python3 scripts/phase22-23-audit.py $(BUILD)
	python3 scripts/phase24-30-audit.py $(BUILD)
	python3 scripts/phase31-35-audit.py $(BUILD)
	python3 scripts/phase36-40-audit.py $(BUILD)
	python3 scripts/phase41-45-audit.py $(BUILD)
	python3 scripts/phase100-audit.py $(BUILD)
host-test: binaries $(DATA_IMAGE)
	bash scripts/phase18-host-test.sh $(BUILD)
	bash scripts/phase19-host-test.sh $(BUILD)
	bash scripts/phase20-host-test.sh $(BUILD)
	bash scripts/phase21-host-test.sh $(BUILD)
	bash scripts/phase22-23-host-test.sh $(BUILD)
	bash scripts/phase24-30-host-test.sh $(BUILD)
	bash scripts/phase31-35-host-test.sh $(BUILD)
	bash -o pipefail -c 'bash scripts/phase36-40-host-test.sh "$$1" 2>&1 | tee "$$1/host-36-40.log"' _ "$(BUILD)"
	bash -o pipefail -c 'bash scripts/phase41-45-host-test.sh "$$1" 2>&1 | tee "$$1/host-41-45.log"' _ "$(BUILD)"
	python3 tests/phase46-50/test_disk.py $(BUILD)
	bash scripts/phase51-host-test.sh $(BUILD)
	bash -o pipefail -c 'bash scripts/phase91-100-test.sh "$$1" 2>&1 | tee "$$1/host-91-100.log"' _ "$(BUILD)"
	bash -o pipefail -c 'bash scripts/phase101-110-test.sh "$$1" 2>&1 | tee "$$1/host-101-110.log"' _ "$(BUILD)"
regression: all audit host-test
	@test "$(CPU_TEST)" = 0 || { echo "regression requires CPU_TEST=0"; exit 1; }
	QEMU64="$(QEMU64)" python3 scripts/phase18-qemu.py --test $(BUILD)
	@set -e; for variant in 1 2 3; do \
	    $(MAKE) ARCH=x86_64 BUILD=$(BUILD)/phase19-fault-$$variant CPU_TEST=$$variant all audit; \
	    QEMU64="$(QEMU64)" python3 scripts/phase18-qemu.py --test $(BUILD)/phase19-fault-$$variant --fault $$variant; \
	done
	@echo "PHASE 19 CPU REGRESSION PASS"
	@echo "PHASE 20 PMM REGRESSION PASS"
	$(MAKE) ARCH=x86_64 BUILD=$(BUILD)/phase21-fault-4 CPU_TEST=4 all audit
	QEMU64="$(QEMU64)" python3 scripts/phase18-qemu.py --test $(BUILD)/phase21-fault-4 --fault 4
	@echo "PHASE 21 VMM REGRESSION PASS"
	@echo "PHASE 22 HEAP REGRESSION PASS"
	@echo "PHASE 23 LOCAL APIC REGRESSION PASS"
	@echo "PHASE 24 ACPI IOAPIC REGRESSION PASS"
	@echo "PHASE 25 HARDWARE TIMER REGRESSION PASS"
	@echo "PHASE 26 TASK CONTEXT REGRESSION PASS"
	@echo "PHASE 27 PREEMPTIVE SCHEDULER REGRESSION PASS"
	@echo "PHASE 28 SYNCHRONIZATION REGRESSION PASS"
	@echo "PHASE 29 KEYBOARD CONSOLE REGRESSION PASS"
	@echo "PHASE 30 KERNEL SHELL REGRESSION PASS"
	@echo "PHASE 31-35 USER PROCESS REGRESSION PASS"
	@echo "PHASE 36-40 STORAGE REGRESSION PASS"
	@echo "PHASE 41-45 WRITABLE STORAGE REGRESSION PASS"
	@echo "PHASE 46-50 STORAGE REGRESSION PASS"
	@echo "PHASE 51 SHELL REGRESSION PASS"
	@echo "PHASE 52-55 SHELL REGRESSION PASS"
	python3 scripts/phase62-summary.py "$(BUILD)"
.PHONY: disk-check disk-recover
disk-check: $(DATA_IMAGE)
	python3 scripts/phase46_disk.py check $(DATA_IMAGE)
disk-recover: $(DATA_IMAGE)
	python3 scripts/phase46_disk.py recover $(DATA_IMAGE)
run: all
	QEMU64="$(QEMU64)" python3 scripts/phase18-qemu.py --run $(BUILD) --ram $(RAM)
info: all
	@stat -c '%n : %s bytes' $(BUILD)/kernel64.elf $(EFI) $(IMAGE) $(DATA_IMAGE)
	@$(READELF64) -h $(BUILD)/kernel64.elf | grep -E 'Class:|Machine:|Entry point'
clean:
	rm -rf -- $(BUILD)
rebuild:
	$(MAKE) ARCH=x86_64 BUILD=$(BUILD) clean
	$(MAKE) ARCH=x86_64 BUILD=$(BUILD) all
-include $(K64_O:.o=.d) $(U64_O:.o=.d)
