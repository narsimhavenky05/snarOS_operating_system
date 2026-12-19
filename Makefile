AS = nasm
CC = i686-elf-gcc
LD = i686-elf-ld
OBJCOPY = i686-elf-objcopy

CFLAGS = -ffreestanding -m32
LDFLAGS = -m elf_i386 -T linker.ld

BUILD = build

KERNEL_OBJECTS = \
	$(BUILD)/entry.o \
	$(BUILD)/kernel.o \
	$(BUILD)/terminal.o \
	$(BUILD)/keyboard.o

all: $(BUILD)/snarOS.img

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/entry.o: kernel/entry.asm | $(BUILD)
	$(AS) -f elf32 kernel/entry.asm -o $(BUILD)/entry.o

$(BUILD)/kernel.o: kernel/kernel.c | $(BUILD)
	$(CC) $(CFLAGS) -c kernel/kernel.c -o $(BUILD)/kernel.o

$(BUILD)/terminal.o: kernel/terminal.c kernel/terminal.h | $(BUILD)
	$(CC) $(CFLAGS) -c kernel/terminal.c -o $(BUILD)/terminal.o

$(BUILD)/keyboard.o: kernel/keyboard.c kernel/keyboard.h kernel/terminal.h | $(BUILD)
	$(CC) $(CFLAGS) -c kernel/keyboard.c -o $(BUILD)/keyboard.o

$(BUILD)/kernel.elf: $(KERNEL_OBJECTS) linker.ld
	$(LD) $(LDFLAGS) -o $(BUILD)/kernel.elf $(KERNEL_OBJECTS)

$(BUILD)/kernel.bin: $(BUILD)/kernel.elf
	$(OBJCOPY) -O binary $(BUILD)/kernel.elf $(BUILD)/kernel.bin

$(BUILD)/boot.bin: boot/boot.asm $(BUILD)/kernel.bin | $(BUILD)
	@KERNEL_SIZE=$$(stat -c%s $(BUILD)/kernel.bin); \
	KERNEL_SECTORS=$$(( (KERNEL_SIZE + 511) / 512 )); \
	echo "Building bootloader for $$KERNEL_SECTORS kernel sectors..."; \
	$(AS) -f bin -dKERNEL_SECTORS=$$KERNEL_SECTORS boot/boot.asm -o $(BUILD)/boot.bin

$(BUILD)/snarOS.img: $(BUILD)/boot.bin $(BUILD)/kernel.bin
	@KERNEL_SIZE=$$(stat -c%s $(BUILD)/kernel.bin); \
	KERNEL_SECTORS=$$(( (KERNEL_SIZE + 511) / 512 )); \
	IMAGE_SECTORS=$$(( KERNEL_SECTORS + 1 )); \
	echo "Kernel size: $$KERNEL_SIZE bytes"; \
	echo "Kernel sectors: $$KERNEL_SECTORS"; \
	echo "Image sectors: $$IMAGE_SECTORS"; \
	dd if=/dev/zero of=$(BUILD)/snarOS.img bs=512 count=$$IMAGE_SECTORS status=none; \
	dd if=$(BUILD)/boot.bin of=$(BUILD)/snarOS.img bs=512 seek=0 conv=notrunc status=none; \
	dd if=$(BUILD)/kernel.bin of=$(BUILD)/snarOS.img bs=512 seek=1 conv=notrunc status=none

run: $(BUILD)/snarOS.img
	qemu-system-i386 -drive format=raw,file=$(BUILD)/snarOS.img

clean:
	rm -f $(BUILD)/*.o \
	      $(BUILD)/*.elf \
	      $(BUILD)/*.bin \
	      $(BUILD)/snarOS.img
