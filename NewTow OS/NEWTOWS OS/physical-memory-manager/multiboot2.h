#ifndef NEWTOWOS_MULTIBOOT2_H
#define NEWTOWOS_MULTIBOOT2_H

#include <stdint.h>

/* Multiboot2 info struct: total_size + reserved, then a stream of tags,
 * each 8-byte aligned, terminated by a type=0 size=8 tag. */
struct multiboot_info_header {
    uint32_t total_size;
    uint32_t reserved;
} __attribute__((packed));

struct multiboot_tag {
    uint32_t type;
    uint32_t size;
} __attribute__((packed));

#define MULTIBOOT_TAG_TYPE_END 0
#define MULTIBOOT_TAG_TYPE_BASIC_MEMINFO 4
#define MULTIBOOT_TAG_TYPE_MMAP 6

struct multiboot_mmap_entry {
    uint64_t addr;
    uint64_t len;
    uint32_t type;
    uint32_t reserved;
} __attribute__((packed));

#define MULTIBOOT_MEMORY_AVAILABLE 1

struct multiboot_tag_mmap {
    uint32_t type;
    uint32_t size;
    uint32_t entry_size;
    uint32_t entry_version;
    struct multiboot_mmap_entry entries[]; /* entry_size may exceed sizeof(entry) — always stride by entry_size, not sizeof() */
} __attribute__((packed));

#endif
