#ifndef NEWTOWOS_PES_ABI_H
#define NEWTOWOS_PES_ABI_H

#include <stdint.h>

/*
 * PES executable format, version 1.
 *
 * A .pes file is a fixed 16-byte header immediately followed by `code_size`
 * bytes of raw, position-DEPENDENT x86 machine code -- there is no
 * relocation table, so every .pes binary must be linked (see
 * src/userprog/linker.ld) to run at exactly PES_LOAD_ADDR. That's a real
 * limitation, not an oversight: it matches where the rest of the kernel is
 * right now (identity-mapped, single address space, no process model yet).
 * Per-process address spaces and position-independent loading are natural
 * follow-ups once ring 3 + a real process model exist -- see the loader
 * README for the honest list of what this does and doesn't do yet.
 */
#define PES_MAGIC 0x31534550u /* "PES1" read as a little-endian uint32_t */

/* Every .pes binary is built and loaded at this exact physical/virtual
 * address (identity-mapped, so the two are the same). This 1MB region is
 * reserved once at boot via pmm_reserve_region(PES_LOAD_ADDR,
 * PES_LOAD_REGION_SIZE) specifically so the PMM/heap can never hand these
 * frames out to something else while a .pes program might be resident.
 * Only one .pes program can be loaded at a time -- there's no notion of
 * multiple simultaneous processes yet. */
#define PES_LOAD_ADDR 0x00600000u
#define PES_LOAD_REGION_SIZE 0x00100000u /* 1MB -- comfortably more than any test program needs */

typedef struct pes_header {
    uint32_t magic;        /* must equal PES_MAGIC */
    uint32_t load_addr;    /* must equal PES_LOAD_ADDR -- a sanity check against building for the wrong address, not used to relocate anything */
    uint32_t entry_offset; /* offset from the start of the code blob to the entry point */
    uint32_t code_size;    /* size in bytes of the code blob following this header */
} __attribute__((packed)) pes_header_t;

#define PES_HEADER_SIZE ((uint32_t)sizeof(pes_header_t))

/* Minimal syscall table handed to every .pes program's entry point. A .pes
 * program is freestanding and links against nothing -- this table is its
 * only way to talk back to the kernel (screen output, for now). Append new
 * fields at the end (never reorder or remove existing ones) so old .pes
 * binaries keep working against a newer kernel. */
typedef struct pes_syscalls {
    void (*write)(const char *s);
    void (*write_dec)(uint32_t n);
    void (*putchar)(char c);
} pes_syscalls_t;

/* Every .pes program's entry point must have exactly this signature. */
typedef void (*pes_entry_fn)(const pes_syscalls_t *sys);

#endif
