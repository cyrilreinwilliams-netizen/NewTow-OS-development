# NEWTOWOS — Stage 6

A from-scratch x86 kernel, booted via GRUB/Multiboot2, with working interrupts, a live keyboard, a physical memory manager, paging, a heap allocator, and a persistent filesystem on disk.

## What this is
- `src/kernel/ata.h` / `ata.c` — ATA PIO driver (primary bus, master drive, 28-bit LBA, polled — no IRQ yet). Reads/writes one 512-byte sector at a time.
- `src/kernel/pesfs.h` / `pesfs.c` — **PESFS**, a from-scratch filesystem: one-block superblock, a block bitmap for allocation, a flat root directory (no subdirectories yet), contiguous-run file storage. Supports format/mount/create/read/delete/list.
- `src/kernel/string.h` / `string.c` — Minimal freestanding `memset`/`memcpy`/`strlen`/`strcmp`/`strncpy` (no libc available in a freestanding kernel build).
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
Requires: `gcc` (with 32-bit support), `nasm`, `xorriso`, `grub-pc-bin`, `qemu-system-x86`, `qemu-utils` (for `qemu-img`) — all installable via apt on Debian/Ubuntu.

```
make          # builds build/newtowos.bin (the raw kernel ELF)
make iso      # wraps it in a bootable build/newtowos.iso via grub-mkrescue
make disk     # creates build/disk.img (16MB, raw) if it doesn't already exist -- PESFS lives here
make run      # builds iso + disk if needed, boots both in QEMU
```

`build/disk.img` persists across `make clean` (only `make clean-disk` removes it) — that's
deliberate, so rebuilding the kernel doesn't wipe out files NEWTOWOS has saved.

No cross-compiler needed — this uses the host gcc with `-m32 -ffreestanding -nostdlib`,
which works fine for a 32-bit protected-mode kernel like this one. You'll want a real
`i686-elf-gcc` cross-compiler once you move to 64-bit long mode later, since host gcc's
default target assumptions (calling conventions, red zone, etc.) will start fighting you.

## Verified
Built and boot-tested in QEMU (`qemu-system-i386 -m 128`), backed by a real 16MB disk image
(`build/disk.img`, created via `make disk`). Confirmed via monitor screendump + OCR that:
- keystrokes injected through the QEMU monitor (`sendkey`) are correctly delivered through the full interrupt pipeline and rendered live on screen, at every stage including with disk I/O live
- physical memory, paging, and heap all report/behave consistently, as in Stages 3-5
- **on a blank disk**, the kernel correctly detects no filesystem, formats PESFS, creates `hello.txt`, and lists it
- **on a completely separate QEMU boot against the same disk image** (not a snapshot, not the same session — a fresh `qemu-system-i386` invocation), the kernel correctly detects the existing PESFS filesystem, mounts it, and reads back the exact contents of `hello.txt` written by the *previous* boot — this is the real test of a working filesystem, since it proves data survived being written to the actual block device and re-read after the "computer" was completely restarted
- a third boot against the same disk confirms the state is stable and the keyboard still works normally alongside disk I/O

One environment gotcha caught along the way: QEMU's format auto-detection restricts writes to
block 0 of a raw disk image unless the format is specified explicitly (`format=raw`) — since
PESFS's superblock lives at block 0, this could have silently prevented `pesfs_format()` from
actually persisting. Fixed by making the Makefile's `run` target pass `format=raw,if=ide`
explicitly rather than relying on `-hda` auto-detection.

## Next stages (see project plan)
1. ~~GDT + IDT + interrupt handling~~ — done (Stage 2)
2. ~~Physical memory manager~~ — done (Stage 3)
3. ~~Paging / virtual memory~~ — done (Stage 4)
4. ~~Heap allocator (`kmalloc`)~~ — done (Stage 5)
5. ~~Block device driver + filesystem~~ — done (Stage 6)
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

## Notes on PESFS
- Files are stored as one contiguous run of blocks — no fragmentation/multi-extent support.
  A file that needs more contiguous space than exists as a single free run will fail to
  create even if the total free space would be enough, until a proper allocator (or
  defragmentation) is added.
- The root directory is flat — no subdirectories. `MAX_DIRENTS` (in `pesfs.c`) caps the total
  file count based on `ROOT_DIR_BLOCKS`.
- `PESFS_TOTAL_BLOCKS` in `pesfs.h` is hardcoded to match the 16MB test disk image
  (`make disk` creates exactly that size). Auto-detecting real disk size via an ATA IDENTIFY
  command is the natural next step before this supports arbitrarily-sized disks.
- The ATA driver is polled (no IRQ14 handling yet) and only talks to the primary bus, master
  drive — fine for a single QEMU disk, but real multi-drive/multi-bus detection would need
  IDENTIFY support too.
- `make clean-disk` wipes the disk image if you want to start over with an unformatted disk;
  regular `make clean` intentionally leaves it alone so rebuilding the kernel doesn't destroy
  your files.
