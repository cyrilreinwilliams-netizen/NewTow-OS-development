# NEWTOWOS — Stage 8

A from-scratch x86 kernel, booted via GRUB/Multiboot2, with working interrupts, a live keyboard, a physical memory manager, paging, a heap allocator, a persistent filesystem, a `.pes` executable loader with the encrypted-file security check, and now the USB boot-gate from the original spec: **NEWTOWOS refuses to finish booting unless a specific USB device is detected.**

## What this is
Source is organized by subsystem rather than kept flat:

- `src/pci/pci.h` / `pci.c` — PCI config space access (I/O ports 0xCF8/0xCFC) and a brute-force bus/slot/function scan to locate devices by class/subclass/prog-if.
- `src/usb/uhci.h` / `uhci.c` — UHCI USB controller driver: global reset and frame-list setup, root port connect detection and reset/enable, and control transfers built from hand-assembled Queue Heads and Transfer Descriptors (no OS USB stack dependency — this talks to the hardware registers directly). Used to perform `GET_DESCRIPTOR(DEVICE)` and read back a connected device's actual vendor/product ID.
- `src/process/pes.h` / `pes.c` — The `.pes` executable format and loader, with the encrypted-file security check.
- `src/filesystem/pesfs.h` / `pesfs.c` — **PESFS**: one-block superblock, a block bitmap for allocation, a flat root directory, contiguous-run file storage.
- `src/disk-driver/ata.h` / `ata.c` — ATA PIO driver (primary bus, master drive, 28-bit LBA, polled).
- `src/heap/kheap.h` / `kheap.c` — First-fit free-list heap allocator.
- `src/pages/paging.h` / `paging.c` (+ `paging_asm.s`) — Identity-maps the first 16MB of physical memory, page-fault handler, enables paging.
- `src/physical-memory-manager/pmm.h` / `pmm.c` — Bitmap physical memory allocator.
- `src/interrupts/` — GDT, IDT, ISR/IRQ dispatch, keyboard driver, and their `.s` stubs.
- `src/kernel/` — `kernel.c` plus small shared pieces: VGA driver, freestanding string functions, port I/O, multiboot2 structs.
- `src/boot/boot.s`, `src/grub/grub.cfg` — Multiboot2 entry stub and GRUB config.
- `tools/` — Host-side helpers for producing `.pes` test payloads (not part of the kernel build).
- `src/linker.ld` — Places the kernel at the standard 1MB physical load address GRUB expects.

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

`make run` passes `-usb -device usb-tablet`, which matches the default (test-only)
`REQUIRED_VENDOR_ID`/`REQUIRED_PRODUCT_ID` in `kernel.c` — without it, NEWTOWOS will correctly
detect no USB controller and halt at the boot-gate check (see "Notes on the USB boot-gate"
below). If you've swapped those constants for a real device's actual IDs, you'll need real
hardware (or a QEMU USB passthrough setup) rather than `usb-tablet` to pass the gate.

No cross-compiler needed — this uses the host gcc with `-m32 -ffreestanding -nostdlib`,
which works fine for a 32-bit protected-mode kernel like this one. You'll want a real
`i686-elf-gcc` cross-compiler once you move to 64-bit long mode later, since host gcc's
default target assumptions (calling conventions, red zone, etc.) will start fighting you.

## Verified
Built and boot-tested in QEMU (`qemu-system-i386 -m 128`), backed by a real 16MB disk image. Confirmed via monitor screendump + OCR that:
- everything from Stages 1-7 (interrupts, keyboard, PMM, paging, heap, PESFS persistence, `.pes` loading + the encrypted-file security check) continues to work identically
- **PCI enumeration** correctly finds QEMU's emulated PIIX3 UHCI controller (vendor `0x8086`, device `0x7020` — the real PIIX3 IDs) and reads its I/O base address from BAR4
- **UHCI port detection + reset** correctly detects a connected device, resets it per the USB spec's timing sequence, and confirms the port ends up enabled
- **A real control transfer** (hand-built SETUP/DATA/STATUS Transfer Descriptors submitted through a Queue Head) correctly performs `GET_DESCRIPTOR(DEVICE)` and reads back the connected device's actual 18-byte USB device descriptor — the returned vendor/product ID (`0x0627:0x0001`) exactly matches QEMU's real identity for the attached `usb-tablet` device, confirming this isn't a fabricated result
- **the boot-gate check itself was verified in all three possible states**: (1) no USB controller present at all → kernel halts before reaching the disk/process demo code, refusing to boot further; (2) a USB controller and the required device are both present → boot continues normally, keyboard input works; (3) a USB controller and *a* device are present, but it doesn't match the required vendor/product ID → kernel halts, and critically, injected keystrokes during the halted state produced no response, confirming this is a genuine `cli;hlt` stop rather than a warning that gets printed and then continues anyway

## Next stages (see project plan)
1. ~~GDT + IDT + interrupt handling~~ — done (Stage 2)
2. ~~Physical memory manager~~ — done (Stage 3)
3. ~~Paging / virtual memory~~ — done (Stage 4)
4. ~~Heap allocator (`kmalloc`)~~ — done (Stage 5)
5. ~~Block device driver + filesystem~~ — done (Stage 6)
6. ~~Process model + `.pes` executable loader~~ — done (Stage 7)
7. ~~USB stack + boot-gate check~~ — done (Stage 8)
8. Actual WiFi chipset driver (talking to the adapter beyond just identifying it) + ring 3 / per-process isolation for the `.pes` loader — see the notes below for what's still missing from each

## Notes for extending the keyboard driver
`keyboard.c`'s scancode table currently only covers unshifted lowercase/number keys — shift,
caps lock, and extended (0xE0-prefixed) scancodes for arrow keys etc. all currently produce
no output.

## Notes on the PMM
The bitmap covers a fixed 4GB address space (128KB, lives in `.bss`) regardless of how much
RAM is actually detected. Only 32-bit arithmetic is used throughout (64-bit division on a
32-bit target needs libgcc helper routines we're not linking against).

## Notes on paging
Only the first 16MB of physical memory is identity-mapped right now. Real per-process address
spaces with ring 3 isolation are still a future step — see the process model notes below.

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
This is deliberately not real process isolation yet. Loaded code runs in kernel mode, in
kernel address space, on the kernel's own stack, as a synchronous function call. There's no
ring 3, no per-process page directory, no memory protection between the "process" and the
kernel, and no scheduler. `.pes` programs must be position-independent by *convention*, not
enforcement (see `tools/hello_pes.c` for the constraints this implies). The "looks encrypted"
check (a chi-square-style byte-distribution uniformity test — see `pes.c`) is a statistical
heuristic, not a certainty; it correctly catches genuinely random/compressed/encrypted data,
but it's not a proof. There's no syscall ABI — loaded programs can only do things achievable
via raw memory writes to fixed hardware addresses, like `hello_pes.c`'s direct VGA access.

## Notes on the USB boot-gate (this stage)
- **`REQUIRED_VENDOR_ID`/`REQUIRED_PRODUCT_ID` in `kernel.c` currently point at QEMU's generic
  HID test device (`0x0627:0x0001`) for testing purposes.** This is a stand-in. To actually
  gate on a real WiFi adapter, plug your real adapter into a real machine running some other
  OS and run `lsusb` (Linux) or check Device Manager's hardware IDs (Windows) to find its
  actual vendor/product ID, then replace those two constants. The detection/reset/identify
  code itself doesn't change — only the two constants it compares against.
- **Only the primary UHCI controller is checked, on 2 root ports.** `UHCI_MAX_PORTS = 2`
  matches the PIIX3 UHCI controller this was built and tested against (both in QEMU and as the
  historically common real-hardware UHCI implementation). A machine with more USB controllers,
  more ports, EHCI/xHCI (USB 2.0/3.0) controllers, or a WiFi adapter plugged into a USB 3.0
  port your BIOS routes through xHCI rather than a UHCI-compatible legacy path would not be
  detected by this driver as written — UHCI is a deliberately simple starting point (I/O port
  based, straightforward TD/QH structures), not a general USB solution. This matters in
  practice: if you build real hardware around this, plug the target adapter into a USB 2.0
  port specifically, or verify your motherboard's UHCI/companion-controller port routing.
- **No SET_ADDRESS.** The driver talks to whatever device is at USB's default address 0,
  which is valid per spec for a single-device-at-a-time identification driver like this one,
  but means it can't currently hold a persistent addressed session with the device or talk to
  more than one non-default-address device at a time. Fine for "is the right adapter plugged
  in," not sufficient for actually driving the adapter's WiFi functionality afterward.
- **Only the device descriptor is read — no configuration/interface/endpoint descriptors,
  and the device is never actually configured (no `SET_CONFIGURATION`).** This driver proves
  device *identity*, not device *functionality*. Actually talking to a WiFi chipset over USB
  (uploading firmware, negotiating an interface, sending/receiving 802.11 frames) is a
  substantially larger driver written against that specific chipset's protocol — Realtek
  RTL8188EU-based adapters are a reasonable target given how common and well-documented they
  are (Linux's in-tree `rtl8188eu` driver is a good reference, albeit not directly reusable
  code). That's the natural next step once the boot-gate itself is confirmed working, which
  this stage establishes.
