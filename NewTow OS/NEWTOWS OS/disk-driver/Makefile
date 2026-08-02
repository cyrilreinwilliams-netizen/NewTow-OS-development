CC := gcc
AS := nasm
LD := ld

CFLAGS := -m32 -std=gnu11 -ffreestanding -fno-stack-protector -fno-pie -no-pie \
          -Wall -Wextra -O2 -Isrc/kernel -c
ASFLAGS := -f elf32
LDFLAGS := -m elf_i386 -T src/linker.ld -nostdlib

BUILD := build
ISODIR := $(BUILD)/isodir

C_SRCS := $(wildcard src/kernel/*.c)
ARCH_ASM_SRCS := $(wildcard src/arch/*.s)

C_OBJS := $(patsubst src/kernel/%.c,$(BUILD)/%.o,$(C_SRCS))
ARCH_OBJS := $(patsubst src/arch/%.s,$(BUILD)/%.o,$(ARCH_ASM_SRCS))

OBJS := $(BUILD)/boot.o $(ARCH_OBJS) $(C_OBJS)

KERNEL := $(BUILD)/newtowos.bin
ISO := $(BUILD)/newtowos.iso
DISK := $(BUILD)/disk.img

.PHONY: all run clean iso disk clean-disk

all: $(KERNEL)

$(BUILD)/boot.o: src/boot/boot.s
	@mkdir -p $(BUILD)
	$(AS) $(ASFLAGS) $< -o $@

$(BUILD)/%.o: src/arch/%.s
	@mkdir -p $(BUILD)
	$(AS) $(ASFLAGS) $< -o $@

$(BUILD)/%.o: src/kernel/%.c
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $< -o $@

$(KERNEL): $(OBJS) src/linker.ld
	$(LD) $(LDFLAGS) $(OBJS) -o $(KERNEL)

iso: $(KERNEL)
	@mkdir -p $(ISODIR)/boot/grub
	cp $(KERNEL) $(ISODIR)/boot/newtowos.bin
	cp src/grub/grub.cfg $(ISODIR)/boot/grub/grub.cfg
	grub-mkrescue -o $(ISO) $(ISODIR) 2>&1 | tail -5

# Only created if it doesn't already exist -- this is where PESFS lives.
# Deleting it (or `make clean-disk`) wipes any files the OS has saved.
disk:
	@if [ ! -f $(DISK) ]; then \
		mkdir -p $(BUILD); \
		qemu-img create -f raw $(DISK) 16M; \
	fi

run: iso disk
	qemu-system-i386 -cdrom $(ISO) -drive file=$(DISK),format=raw,if=ide -serial stdio -display none -no-reboot -no-shutdown &

clean:
	rm -rf $(BUILD)/*.o $(BUILD)/*.bin $(BUILD)/*.iso

clean-disk:
	rm -f $(DISK)
