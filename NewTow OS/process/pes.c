#include "pes.h"
#include "pesfs.h"
#include "kheap.h"
#include "string.h"

static pes_process_t proc_table[PES_MAX_PROCESSES];
static uint32_t proc_count = 0;

static int proc_table_add(const char *name, uint32_t entry_addr, uint32_t code_size) {
    if (proc_count >= PES_MAX_PROCESSES) {
        return -1;
    }
    uint32_t slot = proc_count++;
    strncpy(proc_table[slot].name, name, PES_PROC_NAME_MAX - 1);
    proc_table[slot].name[PES_PROC_NAME_MAX - 1] = '\0';
    proc_table[slot].entry_addr = entry_addr;
    proc_table[slot].code_size = code_size;
    proc_table[slot].state = PES_PROC_RUNNING;
    return (int)slot;
}

#define ENTROPY_SAMPLE_MAX 4096u
#define ENTROPY_SAMPLE_MIN 64u  /* too small a sample to judge reliably below this */

/*
 * Chi-square-style uniformity check, entirely in 32-bit integer arithmetic
 * (see the design note in the project README for why: 64-bit division and
 * multiplication need libgcc helper routines we're not linking against).
 *
 * A perfectly uniform byte distribution -- the hallmark of encrypted or
 * compressed data, where every byte value is equally likely -- drives the
 * sum of squared bucket counts toward its theoretical minimum of
 * sample_len^2 / 256. Real code and text is far more skewed (repeated
 * opcodes, zero padding, ASCII clustering), which pushes that sum well
 * above the uniform floor. Landing close to the floor is the signal we
 * treat as "looks encrypted."
 */
static int looks_encrypted(const uint8_t *data, uint32_t len) {
    uint32_t sample_len = (len < ENTROPY_SAMPLE_MAX) ? len : ENTROPY_SAMPLE_MAX;
    if (sample_len < ENTROPY_SAMPLE_MIN) {
        return 0;
    }

    uint32_t counts[256];
    for (int i = 0; i < 256; i++) counts[i] = 0;
    for (uint32_t i = 0; i < sample_len; i++) counts[data[i]]++;

    uint32_t sum_sq = 0;
    for (int i = 0; i < 256; i++) sum_sq += counts[i] * counts[i];

    uint32_t floor_val = (sample_len * sample_len) / 256u;
    return sum_sq < (floor_val + floor_val / 2u); /* within 50% of the uniform floor */
}

const char *pes_result_string(pes_result_t r) {
    switch (r) {
        case PES_OK: return "ok";
        case PES_ERR_NOT_FOUND: return "file not found";
        case PES_ERR_TOO_SMALL: return "file too small to contain a valid header";
        case PES_ERR_BAD_MAGIC: return "not a valid .pes file (bad magic)";
        case PES_ERR_BAD_HEADER: return "corrupt header (entry/size out of range)";
        case PES_ERR_ENCRYPTED: return "file looked encrypted -- deleted for security";
        case PES_ERR_OUT_OF_MEMORY: return "out of heap memory";
        case PES_ERR_PROCESS_TABLE_FULL: return "process table full";
        default: return "unknown error";
    }
}

pes_result_t pes_exec(const char *name) {
    uint32_t size;
    if (!pesfs_file_size(name, &size)) {
        return PES_ERR_NOT_FOUND;
    }
    if (size < sizeof(pes_header_t)) {
        return PES_ERR_TOO_SMALL;
    }

    uint8_t *buf = (uint8_t *)kmalloc(size);
    if (!buf) {
        return PES_ERR_OUT_OF_MEMORY;
    }

    uint32_t actual_size;
    pesfs_read(name, buf, size, &actual_size);

    pes_header_t *header = (pes_header_t *)buf;
    if (header->magic != PES_MAGIC) {
        kfree(buf);
        return PES_ERR_BAD_MAGIC;
    }

    uint8_t *code = buf + sizeof(pes_header_t);
    uint32_t code_len = actual_size - (uint32_t)sizeof(pes_header_t);

    if (header->code_size > code_len || header->entry_offset >= code_len) {
        kfree(buf);
        return PES_ERR_BAD_HEADER;
    }

    if (looks_encrypted(code, code_len)) {
        kfree(buf);
        pesfs_delete(name); /* security policy: encrypted-looking .pes files are removed on sight */
        return PES_ERR_ENCRYPTED;
    }

    int slot = proc_table_add(name, (uint32_t)(code + header->entry_offset), code_len);
    if (slot < 0) {
        kfree(buf);
        return PES_ERR_PROCESS_TABLE_FULL;
    }

    void (*entry)(void) = (void (*)(void))(code + header->entry_offset);
    entry(); /* synchronous -- see pes.h for why there's no scheduler yet */

    proc_table[slot].state = PES_PROC_EXITED;

    kfree(buf);
    return PES_OK;
}

void pes_list_processes(pes_proc_list_cb cb) {
    for (uint32_t i = 0; i < proc_count; i++) {
        cb(&proc_table[i]);
    }
}
