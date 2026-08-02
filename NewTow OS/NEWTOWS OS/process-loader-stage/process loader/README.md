# NEWTOWOS — Stage 6b: the `.pes` executable loader

Builds on Stage 6 (ATA driver + PESFS). This adds the first half of "Process model +
`.pes` executable loader" from the project plan: NEWTOWOS can now load and run a
program stored as a file on its own filesystem. The other half -- an actual process
model with ring 3 isolation and more than one program resident at a time -- is the
honest next step, described at the end of this file.

## What this is
- `src/kernel/pes_abi.h` -- the `.pes` file format itself: a 16-byte header (magic,
  load address, entry offset, code size) followed by a raw code blob. Also defines
  `pes_syscalls_t`, the function-pointer table every `.pes` program gets handed at
  entry -- its only way to talk back to the kernel, since it isn't linked against
  anything.
- `src/kernel/pes_loader.h` / `pes_loader.c` -- `pes_exec(filename)`: reads the file
  out of PESFS, validates the header, copies the code blob to `PES_LOAD_ADDR`, and
  calls its entry point.
- `src/userprog/hello.c` -- NEWTOWOS's first loaded executable. Freestanding, no
  libc, no static linkage against the kernel -- just prints a message and a sum
  through the syscall table.
- `src/userprog/linker.ld` -- pins `hello.c` to load at `PES_LOAD_ADDR` with its
  entry point (`pes_main`) forced to the very start of the code blob.
- `src/tools/mkpes.c` -- host-side tool: prepends a `pes_header_t` to a raw flat
  binary (from `objcopy -O binary`), producing a `.pes` file. Built and run on the
  machine compiling NEWTOWOS, never part of the kernel image itself.
- `src/tools/bin2c.c` -- host-side tool: turns a `.pes` file into a C byte array so
  it can be `#include`d straight into `kernel.c` and baked into the kernel binary --
  this is how `hello.pes` ends up on a completely blank disk, the same way
  `hello.txt` already gets created from a string literal.
- `src/kernel/kernel.c` -- now reserves the `.pes` load region via
  `pmm_reserve_region()`, writes `hello.pes` to disk if it isn't there yet, and runs
  it via `pes_exec()`.
- `src/kernel/vga.c` / `vga.h` -- added `terminal_write_dec()`. This wasn't actually
  new work: `kernel.c` was already calling it in Stage 6, but it had no definition
  anywhere in the files you gave me -- closing that gap was a prerequisite for
  anything here compiling at all.

## The `.pes` format
```
offset 0:  uint32_t magic         -- must be 0x50455331 ("PES1")
offset 4:  uint32_t load_addr     -- must equal PES_LOAD_ADDR (0x00600000); a sanity
                                     check against building for the wrong target,
                                     not used to relocate anything
offset 8:  uint32_t entry_offset  -- offset from the start of the code blob to the
                                     entry point
offset 12: uint32_t code_size     -- size of the code blob that follows
offset 16: <code_size> bytes of raw x86 machine code
```
There is no relocation table. Every `.pes` binary must be linked to run at exactly
`PES_LOAD_ADDR` -- that's why `src/userprog/linker.ld` exists, and why `mkpes`
checks the header's `load_addr` field against it.

## How a `.pes` program actually runs
There's no ring 3 yet (the GDT still only has the null/kernel-code/kernel-data
descriptors from Stage 2), and no per-process page directory. So for now, "running a
process" means: copy its code into a 1MB region reserved specifically for this
purpose, and call into it directly, in kernel mode, sharing the kernel's own stack.
The loaded program gets a `const pes_syscalls_t *` and can call `write()`,
`write_dec()`, and `putchar()` through it -- that's its entire interface to the
outside world.

This is deliberately the same kind of incremental step Stage 4/5's READMEs describe
for paging and the heap: identity-mapped, single address space, no isolation, with
the real thing (ring 3, TSS, per-process page directories) flagged as the next
stage rather than pretended away.

## Why the load address is reserved via the PMM
`PES_LOAD_ADDR` (0x00600000) and the 1MB region after it are marked permanently used
in the physical memory bitmap via `pmm_reserve_region()`, called right after
`paging_init()` and *before* the heap's frame-grabbing loop in `kernel_main()`. Without
that, there'd be nothing stopping `kmalloc()`/`pmm_alloc_frame()` from eventually
handing those exact frames to something else while a `.pes` program is sitting in
them -- silent corruption waiting to happen. This mirrors the existing pattern
`pmm_init()` already uses to protect the first 1MB and the kernel's own image.

## Build pipeline for a `.pes` program
```
hello.c --(gcc, freestanding)--> hello.o
       --(ld, src/userprog/linker.ld)--> hello.elf
       --(objcopy -O binary)--> hello.bin
       --(mkpes, using entry_offset read from hello.elf's symbol table via nm)--> hello.pes
       --(bin2c)--> hello_pes_blob.h  (#included by kernel.c)
```
`make` wires all of this together automatically -- `make` alone rebuilds
`hello_pes_blob.h` before compiling `kernel.c` if anything upstream changed.
`entry_offset` is computed from `hello.elf`'s symbol table (`nm ... | awk
'$3=="pes_main"'`) rather than hardcoded as 0, even though it always comes out to 0
in practice with the current linker script -- cheap insurance against a future
change to `hello.c` or `linker.ld` silently breaking that assumption.

## Building
Requires everything Stage 6 already required (`gcc` with 32-bit support, `nasm`,
`xorriso`, `grub-pc-bin`, `qemu-system-x86`, `qemu-utils`), plus nothing new -- the
host tools (`mkpes`, `bin2c`) are built with the same host `gcc` already in use, no
extra dependencies.

```
make          # builds hello.pes, hello_pes_blob.h, then build/newtowos.bin
make iso      # wraps it in a bootable build/newtowos.iso
make disk     # creates build/disk.img (16MB, raw) if it doesn't already exist
make run      # builds iso + disk if needed, boots both in QEMU
```

## Verified
- **Compiled in isolation, in a sandbox without `nasm`/QEMU available**: every
  kernel `.c` file (including the new `pes_loader.c` and the updated `kernel.c`)
  compiles cleanly against the real headers with `-Wall -Wextra`, zero warnings
  from any of the new code.
- **The full host-side `.pes` build pipeline was actually run**, not just read
  over: `hello.c` was compiled, linked at `0x00600000`, flattened, and passed
  through `mkpes`/`bin2c`. The resulting header bytes were inspected directly and
  confirm the format: magic `50 45 53 31` ("PES1"), load address `00 00 60 00`
  (0x00600000), entry offset `0`, code size `299` -- all exactly as expected, code
  size matching `hello.bin`'s actual size on disk.
- **Not yet verified**: an actual boot in QEMU. This sandbox has `gcc`/`ld`/`nm`/
  `objcopy` but not `nasm`, `qemu-system-i386`, or `grub-mkrescue`, so the `.s` files
  (`boot.s`, `gdt_flush.s`, etc.) couldn't be assembled and the kernel couldn't be
  fully linked or run here. Before trusting this the way Stage 6's README trusts its
  own boot-screenshot verification, run `make run` in your own dev environment and
  confirm you see `hello.pes not found -- writing it from the embedded image.`,
  `Running hello.pes...`, the program's own three lines of output plus `2 + 2 = 4`,
  and `.pes loader returned: ok`, followed by a clean drop into the existing
  `Type something:` prompt with the keyboard still working. On a second boot against
  the same disk image, you should instead see `hello.pes already exists on disk.`

## Notes / known gaps
- **Only one `.pes` program can be resident at a time**, and only ever at
  `PES_LOAD_ADDR`. There's no notion of multiple concurrent processes, and no
  argument passing beyond the syscall table.
- **No memory protection between the loaded program and the kernel.** A `.pes`
  program executes in ring 0, on the kernel's own stack, with the run of the whole
  kernel's address space visible to it. A bad pointer write in a `.pes` program can
  crash or corrupt the kernel exactly as easily as a bug in `kernel.c` itself. Ring 3
  segments in the GDT + a TSS + a syscall gate (`int 0x80` or similar) + a
  per-process page directory are the real fix, and are the natural next stage now
  that loading/execution itself works.
- **No scheduler, no return-to-shell.** `pes_exec()` runs the program to completion
  inline and returns when it returns; there's no concept of a program that outlives
  the call that launched it.
- **`kmalloc`'s two-pass size query** (`pesfs_read(name, NULL, 0, &size)` to get the
  real size, then a second read into a right-sized buffer) reads the file off disk
  twice. Fine for a 315-byte demo program; worth revisiting if `.pes` files get
  large enough that a double disk read is actually slow.
- **Pre-existing gaps noticed while assembling this stage, not touched here**:
  `ata.c` calls `inw()`/`outw()` which aren't declared anywhere in `io.h`, and
  `paging.c`'s page-fault handler calls `terminal_write_hex()`, which doesn't exist
  anywhere in the files provided. Both currently compile only as implicit
  (`-Wimplicit-function-declaration`) warnings rather than errors, which likely
  means they don't actually link cleanly in a full build. `terminal_write_dec()`
  (used throughout `kernel.c`, actually needed for this stage to build) had the
  same problem and is fixed here in `vga.c`/`vga.h`; the other two are left for you
  to confirm against whatever's actually in `io.c`/your real `vga.c`, since I only
  had what was in the uploaded snapshot to go on.

## Next stages (see project plan)
1. ~~GDT + IDT + interrupt handling~~ -- done (Stage 2)
2. ~~Physical memory manager~~ -- done (Stage 3)
3. ~~Paging / virtual memory~~ -- done (Stage 4)
4. ~~Heap allocator~~ -- done (Stage 5)
5. ~~Block device driver + filesystem (PESFS)~~ -- done (Stage 6)
6. `.pes` executable loader -- done (this stage); **ring 3 process model still open**:
   GDT user code/data segments, a TSS, a syscall entry gate, and per-process page
   directories so more than one program can be resident and none of them can take
   the kernel down with it
7. USB stack + WiFi chipset driver + boot-gate check
