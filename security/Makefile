CC := gcc
AS := nasm
LD := ld

# Every subsystem gets its own folder; new ones just need adding to these two lists.
SRC_DIRS := src/kernel src/interrupts src/pages src/heap src/physical-memory-manager src/disk-driver src/filesystem src/process src/pci src/usb
INCLUDES := $(addprefix -I,$(SRC_DIRS))

CFLAGS := -m32 -std=gnu11 -ffreestanding -fno-stack-protector -fno-pie -no-pie \
          -Wall -Wextra -O2 $(INCLUDES) -c
ASFLAGS := -f elf32
LDFLAGS := -m elf_i386 -T src/linker.ld -nostdlib

BUILD := build
ISODIR := $(BUILD)/isodir

C_SRCS := $(foreach d,$(SRC_DIRS),$(wildcard $(d)/*.c))
ASM_SRCS := $(foreach d,$(SRC_DIRS),$(wildcard $(d)/*.s))

# Object file names are just the basename -- fine as long as no two source
# files across different folders share a filename (true today; if that ever
# changes, these patsubst rules need folder-qualified object names instead).
C_OBJS := $(addprefix $(BUILD)/,$(notdir $(C_SRCS:.c=.o)))
ASM_OBJS := $(addprefix $(BUILD)/,$(notdir $(ASM_SRCS:.s=.o)))

OBJS := $(BUILD)/boot.o $(ASM_OBJS) $(C_OBJS)

KERNEL := $(BUILD)/newtowos.bin
ISO := $(BUILD)/newtowos.iso
DISK := $(BUILD)/disk.img

.PHONY: all run boot clean iso disk clean-disk

all: $(KERNEL)

$(BUILD)/boot.o: src/boot/boot.s
	@mkdir -p $(BUILD)
	$(AS) $(ASFLAGS) $< -o $@

# vpath tells make which directories to search for the .c/.s files these
# pattern rules reference by filename only.
vpath %.c $(SRC_DIRS)
vpath %.s $(SRC_DIRS)

$(BUILD)/%.o: %.s
	@mkdir -p $(BUILD)
	$(AS) $(ASFLAGS) $< -o $@

$(BUILD)/%.o: %.c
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
	qemu-system-i386 -cdrom $(ISO) -drive file=$(DISK),format=raw,if=ide -usb -device usb-tablet -serial stdio -display none -no-reboot -no-shutdown &

boot: run

clean:
	rm -rf $(BUILD)/*.o $(BUILD)/*.bin $(BUILD)/*.iso

clean-disk:
	rm -f $(DISK)
