CC := gcc
AS := nasm
LD := ld

# BUILD must be defined before anything below that references it -- := is
# immediate expansion, so a forward reference here would silently resolve
# to an empty string instead of "build".
BUILD := build
ISODIR := $(BUILD)/isodir
TOOLS := $(BUILD)/tools

CFLAGS := -m32 -std=gnu11 -ffreestanding -fno-stack-protector -fno-pie -no-pie \
          -Wall -Wextra -O2 -Isrc/kernel -I$(BUILD) -c
ASFLAGS := -f elf32
LDFLAGS := -m elf_i386 -T src/linker.ld -nostdlib

# Flags for building .pes user programs. Separate from CFLAGS because these
# link at a fixed address with their own linker script and must never end
# up statically linked against kernel object files.
USERPROG_CFLAGS := -m32 -std=gnu11 -ffreestanding -fno-stack-protector -fno-pic -fno-pie -no-pie \
                    -Wall -Wextra -O2 -c

C_SRCS := $(wildcard src/kernel/*.c)
ARCH_ASM_SRCS := $(wildcard src/arch/*.s)

C_OBJS := $(patsubst src/kernel/%.c,$(BUILD)/%.o,$(C_SRCS))
ARCH_OBJS := $(patsubst src/arch/%.s,$(BUILD)/%.o,$(ARCH_ASM_SRCS))

OBJS := $(BUILD)/boot.o $(ARCH_OBJS) $(C_OBJS)

KERNEL := $(BUILD)/newtowos.bin
ISO := $(BUILD)/newtowos.iso
DISK := $(BUILD)/disk.img

# Every .pes program must be built for this exact address -- keep in sync
# with PES_LOAD_ADDR in src/kernel/pes_abi.h.
PES_LOAD_ADDR := 0x00600000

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

# kernel.c #includes the generated hello_pes_blob.h -- make sure it exists
# (and is up to date) before kernel.c is compiled. The pattern rule above
# still supplies the actual compile recipe; this just adds a prerequisite.
$(BUILD)/kernel.o: $(BUILD)/hello_pes_blob.h

$(KERNEL): $(OBJS) src/linker.ld
	$(LD) $(LDFLAGS) $(OBJS) -o $(KERNEL)

# --- host-side build tools (compiled with the host's normal gcc, not the
# freestanding kernel flags -- these need stdio/stdlib) ---

$(TOOLS)/mkpes: src/tools/mkpes.c
	@mkdir -p $(TOOLS)
	$(CC) -O2 -Wall -Wextra $< -o $@

$(TOOLS)/bin2c: src/tools/bin2c.c
	@mkdir -p $(TOOLS)
	$(CC) -O2 -Wall -Wextra $< -o $@

# --- .pes userprog pipeline: hello.c -> hello.elf -> hello.bin -> hello.pes
# -> hello_pes_blob.h, embedded straight into the kernel image ---

$(BUILD)/hello.o: src/userprog/hello.c
	@mkdir -p $(BUILD)
	$(CC) $(USERPROG_CFLAGS) $< -o $@

$(BUILD)/hello.elf: $(BUILD)/hello.o src/userprog/linker.ld
	$(LD) -m elf_i386 -T src/userprog/linker.ld -nostdlib $(BUILD)/hello.o -o $@

$(BUILD)/hello.bin: $(BUILD)/hello.elf
	objcopy -O binary $< $@

# entry_offset is computed from the linked ELF's symbol table rather than
# assumed to be 0 -- cheap insurance against the linker script or hello.c
# changing later in a way that quietly breaks that assumption.
$(BUILD)/hello.pes: $(BUILD)/hello.bin $(TOOLS)/mkpes
	$(eval ENTRY_ADDR := $(shell nm $(BUILD)/hello.elf | awk '$$3=="pes_main"{print $$1}'))
	$(eval ENTRY_OFFSET := $(shell printf '%d' $$(( 0x$(ENTRY_ADDR) - $(PES_LOAD_ADDR) )) ))
	$(TOOLS)/mkpes $(PES_LOAD_ADDR) $(ENTRY_OFFSET) $(BUILD)/hello.bin $@

$(BUILD)/hello_pes_blob.h: $(BUILD)/hello.pes $(TOOLS)/bin2c
	$(TOOLS)/bin2c $(BUILD)/hello.pes hello_pes_blob $@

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
	rm -rf $(BUILD)/*.o $(BUILD)/*.bin $(BUILD)/*.elf $(BUILD)/*.iso $(BUILD)/*.h $(BUILD)/*.pes $(TOOLS)

clean-disk:
	rm -f $(DISK)
