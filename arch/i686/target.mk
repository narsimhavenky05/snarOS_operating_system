# Current reference target only. Tool names can be overridden on make's
# command line for the native -m32 CI lane; no environment-name collision.
AS = nasm
GAS = i686-elf-as
CC = i686-elf-gcc
LD = i686-elf-ld
OBJCOPY = i686-elf-objcopy
ARCH_CPPFLAGS = -I$(ARCH_DIR)/include -Ikernel -DSNAROS_ARCH_I686=1
ARCH_CFLAGS = -m32 -mno-80387 -mno-mmx -mno-sse -mno-sse2
ARCH_LDFLAGS = -m elf_i386 -T linker.ld -z noexecstack
ARCH_NASM_FORMAT = elf32
ARCH_GAS_FLAGS = --32 --divide
ARCH_QEMU = qemu-system-i386
