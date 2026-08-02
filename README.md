[README.md](https://github.com/user-attachments/files/30625829/README.md)
# NEWTOWOS — Stage 7

A from-scratch x86 kernel, booted via GRUB/Multiboot2, with working interrupts, a live keyboard, a physical memory manager, paging, a heap allocator, a persistent filesystem, and a `.pes` executable loader with the encrypted-file security check from the original spec.

## What this is
Source is organized by subsystem rather than kept flat:

- `src/process/pes.h` / `pes.c` — The `.pes` executable format and loader. Reads a file from PESFS, validates its header, runs a chi-square-style "does this look encrypted/packed" check on the code before executing anything, and either loads-and-calls the entry point or deletes the file and refuses to run it. Keeps a small process table (name, entry address, state) of what's run so far.
- `src/filesystem/pesfs.h` / `pesfs.c` — **PESFS**: one-block superblock, a block bitmap for allocation, a flat root directory, contiguous-run file storage. Supports format/mount/create/read/delete/list.
- `src/disk-driver/ata.h` / `ata.c` — ATA PIO driver (primary bus, master drive, 28-bit LBA, polled — no IRQ yet). Reads/writes one 512-byte sector at a time.
- `src/heap/kheap.h` / `kheap.c` — First-fit free-list heap allocator (`kmalloc`/`kfree`) with block splitting and adjacent-free-block coalescing.
- `src/pages/paging.h` / `paging.c` (+ `paging_asm.s`) — Identity-maps the first 16MB of physical memory, installs a page-fault handler, enables paging via CR0.
- `src/physical-memory-manager/pmm.h` / `pmm.c` — Bitmap physical memory allocator, parses the multiboot2 memory map.
- `src/interrupts/` — GDT, IDT, ISR/IRQ dispatch, the keyboard driver, and their `.s` stubs.
- `src/kernel/` — `kernel.c` plus small shared pieces: VGA driver, freestanding string functions, port I/O, multiboot2 structs.
- `src/boot/boot.s`, `src/grub/grub.cfg` — Multiboot2 entry stub and GRUB config.
- `tools/` — Host-side (not part of the kernel build) helpers for producing `.pes` test payloads: `hello_pes.c` (a real, position-independent-enough test program), `build_pes_blobs.py` (compiles it and a deliberately-random "looks encrypted" payload into `pes_blobs.h`, which `kernel.c` embeds directly so the demo doesn't depend on external files existing on the test disk).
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
Built and boot-tested in QEMU (`qemu-system-i386 -m 128`), backed by a real 16MB disk image. Confirmed via monitor screendump + OCR that:
- keystrokes injected through the QEMU monitor are correctly delivered through the full interrupt pipeline at every stage
- memory management (PMM/paging/heap) and PESFS persistence all behave consistently with Stages 3-6
- **on a fresh disk**: `hello.pes` (a real, deliberately position-independent-enough test program) and `encrypted.pes` (a deliberately random/high-entropy payload) both get created, then `hello.pes` runs successfully — confirmed not just by "no error" but by a proof-of-execution magic value (`0xC0DEC0DE`) that the loaded code itself writes to a fixed scratch address, which the kernel reads back and confirms matches — and separately, `encrypted.pes` is correctly flagged by the "looks encrypted" heuristic, refused execution, and **deleted from disk**, which the kernel then confirms by checking the file no longer exists
- **on a second, separate boot against the same disk**: `hello.pes` is found already on disk (not recreated), loaded fresh via `pesfs_read`, and executed successfully again — the more realistic real-world case of running a program that was saved on a previous session rather than one just written moments earlier in the same run. Its VGA text output (`Hello from .pes!`) was also visible on screen this time, in addition to the magic-value proof.
- keyboard input continues to work normally after running loaded `.pes` programs

## Next stages (see project plan)
1. ~~GDT + IDT + interrupt handling~~ — done (Stage 2)
2. ~~Physical memory manager~~ — done (Stage 3)
3. ~~Paging / virtual memory~~ — done (Stage 4)
4. ~~Heap allocator (`kmalloc`)~~ — done (Stage 5)
5. ~~Block device driver + filesystem~~ — done (Stage 6)
6. ~~Process model + `.pes` executable loader~~ — done (Stage 7)
7. USB stack + WiFi chipset driver + boot-gate check (the "only boots with a specific WiFi adapter plugged in" requirement)

## Notes for extending the keyboard driver
`keyboard.c`'s scancode table currently only covers unshifted lowercase/number keys — shift,
caps lock, and extended (0xE0-prefixed) scancodes for arrow keys etc. all currently produce
no output. That's the natural next add whenever you want more than lowercase typing.

## Notes on the PMM
The bitmap covers a fixed 4GB address space (128KB, lives in `.bss`) regardless of how much
RAM is actually detected — memory beyond what's physically present just stays permanently
marked "used" and is never handed out. Only 32-bit arithmetic is used throughout (even though
multiboot2 mmap entries are 64-bit) since 64-bit division on a 32-bit target needs libgcc
helper routines we're not linking against — addresses above 4GB are simply skipped.

## Notes on paging
Only the first 16MB of physical memory is identity-mapped right now (`IDENTITY_MAP_MB` in
`paging.c`). This is still identity mapping only (virtual == physical everywhere); real
per-process address spaces with a non-identity layout, and actual ring 3 isolation, are the
natural evolution of the process model once a scheduler exists to make isolation matter.

## Notes on the heap
`kmalloc()` doesn't grow the heap dynamically yet — if it runs out of the initial ~1MB, it
returns 0 rather than requesting more frames from the PMM.

## Notes on PESFS
Files are stored as one contiguous run of blocks (no fragmentation/multi-extent support), the
root directory is flat (no subdirectories), and `PESFS_TOTAL_BLOCKS` is hardcoded to match the
16MB test disk image. `make clean-disk` wipes it if you want to start over.

One environment gotcha from when this was built: QEMU's format auto-detection restricts writes
to block 0 of a raw disk image unless the format is specified explicitly (`format=raw`) — since
PESFS's superblock lives at block 0, this could silently prevent `pesfs_format()` from actually
persisting. The Makefile's `run` target passes `format=raw,if=ide` explicitly to avoid this;
worth remembering if you ever invoke `qemu-system-i386` by hand instead of via `make run`.

## Notes on the process model / `.pes` loader
- **This is deliberately not real process isolation yet.** Loaded code runs in kernel mode,
  in kernel address space, on the kernel's own stack, as a synchronous function call —
  `pes_exec()` blocks until the loaded code's entry function returns. There's no ring 3, no
  per-process page directory, no memory protection between the "process" and the kernel, and
  no scheduler (so no two `.pes` programs can run concurrently). A misbehaving `.pes` program
  can currently crash or corrupt the whole kernel, exactly like a misbehaving kernel module
  would on a real OS. Ring 3 + per-process address spaces + a preemptive scheduler is the
  natural follow-up once there's a reason to actually run untrusted code.
- **`.pes` programs must be position-independent by convention, not by enforcement.** There's
  no relocation step — code is executed directly from wherever `kmalloc()` happened to place
  it in the heap, which varies between boots. `tools/hello_pes.c` documents the constraints
  this implies (no string literals, no globals, no calls to other functions — only immediates
  and legitimate fixed hardware addresses like VGA memory). Nothing currently checks that a
  `.pes` file actually obeys this; a program that violates it will simply crash or behave
  incorrectly, not fail cleanly at load time.
- **The "looks encrypted" check is a heuristic, not a certainty.** It's a chi-square-style
  uniformity test on the byte distribution (see the comment above `looks_encrypted()` in
  `pes.c` for the reasoning) — genuinely random or well-compressed/encrypted data trips it
  reliably, but it's a statistical signal, not a proof. A highly unusual but legitimate
  program (e.g. one embedding pre-compressed data as part of its own payload) could in theory
  false-positive and get deleted. There's currently no way to mark a file as exempt.
- **No syscall ABI.** Loaded programs can only do things achievable via raw memory writes
  (like `hello_pes.c`'s direct VGA access) — there's no mechanism yet for a `.pes` program to
  ask the kernel to do something on its behalf (read a file, print via the kernel's terminal
  functions, etc.). That's the natural next addition once there's a reason for `.pes` programs
  to do more than poke fixed hardware addresses directly.













# NEWTOWOS — what should be noted for the coders that use AI 

# should be accounted
 1. use QEMU, grab a screendump through the monitor, and OCR'd the text back to confirm it matches what the code should print (rather than just trusting the compile  succeeded). do the same for everything.
 2. programmers (humans) are responsible for compiling .pes files in our OS 
 3. this OS is paid for since we dont include adds (no monthly subscriptions) 

# stages (see project plan)
1. ~~GDT + IDT + interrupt handling~~ -- done (Stage 2)
2. ~~Physical memory manager~~ -- done (Stage 3)
3. ~~Paging / virtual memory~~ -- done (Stage 4)
4. ~~Heap allocator~~ -- done (Stage 5)
5. ~~Block device driver + filesystem (PESFS)~~ -- done (Stage 6)
6. `.pes` executable loader -- done (this stage); **ring 3 process model still open**:
   GDT user code/data segments, a TSS, a syscall entry gate, and per-process page
   directories so more than one program can be resident and none of them can take
   the kernel down with it
7. add the ring 3 to the os for secure boot and secure 
8. USB stack + WiFi chipset driver + boot-gate check

# fast / quckness 
 always be quick so we can do this OS peoject quickly 



  [NOTES.md](https://github.com/user-attachments/files/30625831/NOTES.md)

