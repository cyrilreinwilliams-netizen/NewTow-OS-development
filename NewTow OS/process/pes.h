#ifndef NEWTOWOS_PES_H
#define NEWTOWOS_PES_H

#include <stdint.h>

/* .pes file format:
 *
 *   offset 0:  pes_header_t (16 bytes)
 *   offset 16: raw executable code, code_size bytes long
 *
 * The code is called as a plain void(void) function starting at
 * entry_offset bytes into the code region. It must be self-contained --
 * no calls into kernel functions (there's no syscall ABI yet), no absolute
 * data references that assume a fixed load address. See tools/hello_pes.c
 * for a minimal example that follows these rules.
 */
#define PES_MAGIC 0x31534550u /* bytes 'P','E','S','1' as a little-endian uint32 */

typedef struct pes_header {
    uint32_t magic;
    uint32_t entry_offset;
    uint32_t code_size;
    uint32_t reserved;
} __attribute__((packed)) pes_header_t;

typedef enum pes_result {
    PES_OK = 0,
    PES_ERR_NOT_FOUND,
    PES_ERR_TOO_SMALL,
    PES_ERR_BAD_MAGIC,
    PES_ERR_BAD_HEADER,     /* entry_offset/code_size don't fit the file */
    PES_ERR_ENCRYPTED,      /* looked encrypted -- file has been deleted */
    PES_ERR_OUT_OF_MEMORY,
    PES_ERR_PROCESS_TABLE_FULL,
} pes_result_t;

typedef enum pes_proc_state {
    PES_PROC_UNUSED = 0,
    PES_PROC_RUNNING,
    PES_PROC_EXITED,
} pes_proc_state_t;

#define PES_MAX_PROCESSES 16
#define PES_PROC_NAME_MAX 28

typedef struct pes_process {
    char name[PES_PROC_NAME_MAX];
    uint32_t entry_addr;
    uint32_t code_size;
    pes_proc_state_t state;
} pes_process_t;

/* Loads name.pes from PESFS and runs it (a plain function call into the
 * loaded code -- see the file-format note above for what that requires).
 * If the file's content looks encrypted/packed, it is deleted from disk
 * instead of being run and PES_ERR_ENCRYPTED is returned. Blocks until the
 * process's entry function returns; there's no scheduler yet, so this is
 * cooperative and synchronous by nature, not a design choice to revisit
 * lightly -- concurrent processes need a timer IRQ + context switching
 * first. */
pes_result_t pes_exec(const char *name);

const char *pes_result_string(pes_result_t r);

typedef void (*pes_proc_list_cb)(const pes_process_t *proc);
void pes_list_processes(pes_proc_list_cb cb);

#endif
