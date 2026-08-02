# NEWTOWOS — Stage 5

A from-scratch x86 kernel, booted via GRUB/Multiboot2, with working interrupts, a live keyboard, a physical memory manager, paging, and a heap allocator.

## What this is
- `src/kernel/kheap.h` / `kheap.c` — First-fit free-list heap allocator (`kmalloc`/`kfree`) with block splitting and adjacent-free-block coalescing.
- `src/kernel/paging.h` / `paging.c` — Builds a page directory + page tables identity-mapping the first 16MB of physical memory, installs a page-fault handler (reads CR2 for the faulting address, decodes the error code), and enables paging via CR0.
- `src/arch/paging_asm.s` — Loads CR3 with the page directory's physical address and sets the PG bit in CR0.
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
- keystrokes injected through the QEMU monitor (`sendkey`) are correctly delivered through the full interrupt pipeline and rendered live on screen, at every stage including with paging and the heap live
- the physical memory manager correctly parses the multiboot2 memory map and reports frame counts consistent with the 128MB assigned to the VM
- with paging enabled, writes through identity-mapped virtual addresses land in and read back correctly from the corresponding physical frames
- in a separate throwaway test build, deliberately writing to unmapped memory correctly triggers the page fault handler with accurate diagnostics rather than corrupting memory
- three differently-sized `kmalloc()` allocations return distinct, independently-writable addresses; after `kfree()`-ing the middle one, a same-sized `kmalloc()` reuses the exact same address, proving the free-list correctly tracks and reuses freed space

**A real bug was caught and fixed during this stage**: the heap was initially placed starting at the `kernel_end` linker symbol, without accounting for the fact that `paging_init()` had already consumed the frames immediately after `kernel_end` for its own page directory and page tables. Writing into the heap was silently corrupting live page table entries, which caused a cascading page-fault-inside-page-fault that escalated to a double fault and then a triple fault (full CPU reset). This was caught via QEMU's `-d int` interrupt logging plus `info registers`, which showed the same EIP (the entry of the shared ISR stub) faulting repeatedly. The fix: place the heap using `pmm_alloc_frame()` in a loop instead of assuming an address is free — the PMM already knows which frames paging consumed and will never hand them out again.

## Next stages (see project plan)
1. ~~GDT + IDT + interrupt handling~~ — done (Stage 2)
2. ~~Physical memory manager~~ — done (Stage 3)
3. ~~Paging / virtual memory~~ — done (Stage 4)
4. ~~Heap allocator (`kmalloc`)~~ — done (Stage 5)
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

## Notes on paging
Only the first 16MB of physical memory is identity-mapped right now (`IDENTITY_MAP_MB` in
`paging.c`) — anything beyond that will page-fault if touched, by design, since we don't have
a heap or process address spaces yet to justify mapping more. This is also still identity
mapping only (virtual == physical everywhere); real per-process address spaces with a
non-identity layout come with the process model in a later stage, and will need each process
to get its own page directory rather than sharing this one kernel directory.

## Notes on the heap
`kmalloc()` doesn't grow the heap dynamically yet — if it runs out of the initial ~1MB (or
less, if `pmm_alloc_frame()` couldn't find that many contiguous frames; check the printed
heap size at boot), it returns 0 rather than requesting more frames from the PMM. Growing the
heap on demand (calling back into `pmm_alloc_frame()` when the free list can't satisfy a
request) is a natural follow-up once something actually needs more than ~1MB of kernel heap.
