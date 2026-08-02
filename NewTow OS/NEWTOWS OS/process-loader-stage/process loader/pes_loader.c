#include <stdint.h>
#include "pes_loader.h"
#include "pes_abi.h"
#include "pesfs.h"
#include "kheap.h"
#include "vga.h"

pes_result_t pes_exec(const char *filename) {
    uint32_t file_size = 0;

    /* First pass: max_len=0 means pesfs_read copies nothing (it checks
     * `copied < max_len` before ever touching out_buf), but it still
     * reports the file's true on-disk size in *out_size. That lets us
     * size the staging allocation exactly on the second pass below,
     * without needing a separate pesfs_stat()-style call. Passing a null
     * out_buf here is safe for exactly that reason. */
    if (!pesfs_read(filename, (uint8_t *)0, 0, &file_size)) {
        return PES_ERR_NOT_FOUND;
    }

    if (file_size < PES_HEADER_SIZE) {
        return PES_ERR_TOO_SMALL;
    }

    uint8_t *file_buf = (uint8_t *)kmalloc(file_size);
    if (!file_buf) {
        return PES_ERR_NOMEM;
    }

    uint32_t got_size = 0;
    pesfs_read(filename, file_buf, file_size, &got_size);

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-align"
    /* Safe despite the packed struct's reported alignment of 1: kmalloc's
     * ALIGNMENT is 8 bytes (see kheap.c), well above what pes_header_t's
     * uint32_t members need. */
    const pes_header_t *hdr = (const pes_header_t *)file_buf;
#pragma GCC diagnostic pop

    if (hdr->magic != PES_MAGIC) {
        kfree(file_buf);
        return PES_ERR_BAD_MAGIC;
    }
    if (hdr->load_addr != PES_LOAD_ADDR) {
        kfree(file_buf);
        return PES_ERR_BAD_LOAD_ADDR;
    }
    if (hdr->code_size > PES_LOAD_REGION_SIZE) {
        kfree(file_buf);
        return PES_ERR_TOO_BIG;
    }
    if (hdr->entry_offset >= hdr->code_size) {
        kfree(file_buf);
        return PES_ERR_ENTRY_OUT_OF_RANGE;
    }
    if (file_size - PES_HEADER_SIZE < hdr->code_size) {
        /* The file is shorter than the header claims -- something wrote a
         * truncated .pes file. Refuse rather than run partial/garbage code. */
        kfree(file_buf);
        return PES_ERR_TOO_SMALL;
    }

    uint32_t code_size = hdr->code_size;
    uint32_t entry_offset = hdr->entry_offset;

    uint8_t *dest = (uint8_t *)PES_LOAD_ADDR;
    const uint8_t *code = file_buf + PES_HEADER_SIZE;
    for (uint32_t i = 0; i < code_size; i++) {
        dest[i] = code[i];
    }

    kfree(file_buf); /* the copy now sitting at PES_LOAD_ADDR is the only one that matters from here on */

    static const pes_syscalls_t syscalls = {
        .write = terminal_write,
        .write_dec = terminal_write_dec,
        .putchar = terminal_putchar,
    };

    pes_entry_fn entry = (pes_entry_fn)(PES_LOAD_ADDR + entry_offset);
    entry(&syscalls);

    return PES_OK;
}

const char *pes_result_str(pes_result_t result) {
    switch (result) {
        case PES_OK:                      return "ok";
        case PES_ERR_NOT_FOUND:           return "file not found";
        case PES_ERR_TOO_SMALL:           return "file too small / truncated";
        case PES_ERR_BAD_MAGIC:           return "bad magic (not a .pes file)";
        case PES_ERR_BAD_LOAD_ADDR:       return "built for the wrong load address";
        case PES_ERR_ENTRY_OUT_OF_RANGE:  return "entry point outside code";
        case PES_ERR_TOO_BIG:             return "code too big for the reserved region";
        case PES_ERR_NOMEM:               return "out of kernel heap memory";
        default:                          return "unknown pes_result_t";
    }
}
