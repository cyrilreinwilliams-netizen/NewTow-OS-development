/*
 * Every .pes program links against this script. It must match
 * PES_LOAD_ADDR in src/kernel/pes_abi.h exactly -- there's no relocation,
 * so a binary linked at the wrong address will crash the instant it's
 * loaded and jumped to.
 *
 * pes_main is placed in its own .text.entry section, and that section is
 * placed first, so the entry point always lands at the very start of the
 * code blob. The Makefile still computes entry_offset from the linked
 * ELF's symbol table via `nm` rather than assuming it's 0 -- cheap
 * insurance against this file or hello.c changing later in a way that
 * breaks that assumption silently.
 */
ENTRY(pes_main)

SECTIONS
{
    . = 0x00600000;

    .text.entry : { *(.text.entry) }
    .text       : { *(.text*) }
    .rodata     : { *(.rodata*) }
    .data       : { *(.data*) }
    .bss        : { *(.bss*) *(COMMON) }

    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
