#ifndef NEWTOWOS_PES_LOADER_H
#define NEWTOWOS_PES_LOADER_H

typedef enum pes_result {
    PES_OK = 0,
    PES_ERR_NOT_FOUND,          /* no such file in PESFS */
    PES_ERR_TOO_SMALL,          /* file smaller than a header, or truncated relative to its own code_size */
    PES_ERR_BAD_MAGIC,          /* header present but magic doesn't match -- not a .pes file */
    PES_ERR_BAD_LOAD_ADDR,      /* header's load_addr doesn't match PES_LOAD_ADDR -- built for the wrong target */
    PES_ERR_ENTRY_OUT_OF_RANGE, /* entry_offset >= code_size */
    PES_ERR_TOO_BIG,            /* code_size exceeds PES_LOAD_REGION_SIZE */
    PES_ERR_NOMEM,              /* kmalloc failed for the staging buffer */
} pes_result_t;

/* Loads a .pes file by name from the mounted PESFS, copies its code blob to
 * PES_LOAD_ADDR, and calls its entry point, passing the kernel's syscall
 * table. Returns once the program's entry point returns.
 *
 * There is no process model yet: this runs the program to completion
 * inline, in kernel mode (ring 0), sharing the kernel's own stack and
 * address space. A misbehaving .pes program can crash or corrupt the
 * kernel -- there is no memory protection between "process" and kernel
 * yet. That isolation is the natural next stage (ring 3 segments + TSS +
 * per-process page directories), once this loading/execution path itself
 * is working. */
pes_result_t pes_exec(const char *filename);

/* Human-readable description of a pes_result_t, for diagnostics. */
const char *pes_result_str(pes_result_t result);

#endif
