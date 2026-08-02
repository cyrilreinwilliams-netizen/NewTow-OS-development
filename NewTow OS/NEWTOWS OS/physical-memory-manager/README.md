# NEWTOWOS — Stage 3

A from-scratch x86 kernel, booted via GRUB/Multiboot2, with working interrupts, a live keyboard, and a physical memory manager.

## What this is
- `src/kernel/multiboot2.h` — Structures for walking the Multiboot2 info block GRUB hands us (tag stream + memory map entries).
- `src/kernel/pmm.h` / `pmm.c` — Bitmap physical memory allocator. Parses the multiboot2 memory map, reserves the first 1MB and the kernel's own footprint, then hands out/reclaims 4K frames.
- `src/boot/boot.s` — Multiboot2 header + 32-bit entry stub. Sets up a stack and calls into C.
- `src/kernel/kernel.c` — Kernel entry point. Validates the multiboot2 magic, brings up GDT/IDT/PIC/keyboard, enables interrupts, then idles.
- `src/kernel/vga.c` / `vga.h` — Direct VGA text-mode driver (writes to 0xB8000). Currently themed green/cyan-on-black.
- `src/kernel/io.h` — `inb`/`outb`/`io_wait` port I/O helpers used throughout the interrupt code.
- `src/kernel/gdt.c` / `gdt.h` — Flat 4GB GDT (null, kernel code, kernel data). Required before interrupts can safely fire.
- `src/kernel/idt.c` / `idt.h` — The 256-entry IDT the CPU consults on every interrupt/exception.
- `src/kernel/isr.c` / `isr.h` — Sets up all 32 CPU exception gates and 16 hardware IRQ gates, remaps the PIC off vectors 0-31, handles EOI, and dispatches to registered handlers. `registers_t` is the register snapshot handlers receive.
- `src/kernel/keyboard.c` / `keyboard.h` — IRQ1 handler; reads scancodes from port 0x60, translates via a US QWERTY Set-1 table, feeds the VGA terminal.
- `src/arch/gdt_flush.s`, `idt_load.s` — Tiny asm shims for `lgdt`/`lidt` (and reloading segment registers/CS, which C can't do directly).
- `src/arch/isr_stubs.s` — One stub per interrupt vector (48 total), all funneling into two common handlers that build a `registers_t` and call into C.
- `src/linker.ld` — Places the kernel at the standard 1MB physical load address GRUB expects.
- `src/grub/grub.cfg` — Tells GRUB to multiboot2-load `newtowos.bin`.

## Building
Requires: `gcc` (with 32-bit support), `nasm`, `xorriso`, `grub-pc-bin`, `qemu-system-x86` (all installable via apt on Debian/Ubuntu).

```
make          # builds build/newtowos.bin (the raw kernel ELF)
make iso      # wraps it in a bootable build/newtowos.iso via grub-mkrescue
make run      # boots the ISO in QEMU
```

No cross-compiler needed — this uses the host gcc with `-m32 -ffreestanding -nostdlib`,
which works fine for a 32-bit protected-mode kernel like this one. You'll want a real
`i686-elf-gcc` cross-compiler once you move to 64-bit long mode later, since host gcc's
default target assumptions (calling conventions, red zone, etc.) will start fighting you.

## Verified
Built and boot-tested in QEMU (`qemu-system-i386 -m 128`). Confirmed via monitor screendump + OCR that:
- keystrokes injected through the QEMU monitor (`sendkey`) are correctly delivered through the full interrupt pipeline and rendered live on screen
- the physical memory manager correctly parses the multiboot2 memory map, reports total/free frame counts consistent with the 128MB assigned to the VM, hands out sequential frame addresses, and correctly recovers the free count after freeing a frame

## Next stages (see project plan)
1. ~~GDT + IDT + interrupt handling~~ — done (Stage 2)
2. ~~Physical memory manager~~ — done (Stage 3)
3. Paging / virtual memory
4. Heap allocator (`kmalloc`) — built on top of paging, gives you `malloc`-style allocation instead of only whole 4K frames
5. Block device driver (ATA/IDE PIO) + filesystem (FAT32 read-only, then a custom writable FS)
6. Process model + `.pes` executable loader
7. USB stack + WiFi chipset driver + boot-gate check

## Notes for extending the keyboard driver
`keyboard.c`'s scancode table currently only covers unshifted lowercase/number keys — shift,
caps lock, and extended (0xE0-prefixed) scancodes for arrow keys etc. all currently produce
no output. That's the natural next add whenever you want more than lowercase typing.

## Notes on the PMM
The bitmap covers a fixed 4GB address space (128KB, lives in `.bss`) regardless of how much
RAM is actually detected — memory beyond what's physically present just stays permanently
marked "used" and is never handed out. This is simpler than dynamically sizing the bitmap but
wastes a little `.bss` space; worth revisiting if you ever care about that 128KB. Only 32-bit
arithmetic is used throughout (even though multiboot2 mmap entries are 64-bit) since 64-bit
division on a 32-bit target needs libgcc helper routines we're not linking against — addresses
above 4GB are simply skipped, which is fine for a kernel that isn't using PAE or long mode yet.
