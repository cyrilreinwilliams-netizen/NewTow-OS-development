#ifndef NEWTOWOS_PESFS_H
#define NEWTOWOS_PESFS_H

#include <stdint.h>

#define PESFS_BLOCK_SIZE 512u /* matches one ATA sector exactly, deliberately */

/* Sized for a 16MB disk (32768 * 512B blocks) -- the test disk image this
 * was built and verified against. Auto-detecting actual disk size via
 * ATA IDENTIFY is a natural improvement once more than one disk size
 * needs to be supported. */
#define PESFS_TOTAL_BLOCKS 32768u

typedef struct pesfs_superblock {
    uint32_t magic;
    uint32_t total_blocks;
    uint32_t bitmap_start;
    uint32_t bitmap_blocks;
    uint32_t root_dir_start;
    uint32_t root_dir_blocks;
    uint32_t data_start;
    uint8_t reserved[PESFS_BLOCK_SIZE - 7 * 4]; /* pads struct to exactly one block */
} __attribute__((packed)) pesfs_superblock_t;

#define PESFS_NAME_MAX 27 /* + implicit null terminator within the 28-byte field */

typedef struct pesfs_dirent {
    char name[28];
    uint32_t size;        /* file size in bytes */
    uint32_t start_block; /* first block of a contiguous run holding the file's data */
    uint8_t used;
    uint8_t reserved[3];
} __attribute__((packed)) pesfs_dirent_t;

typedef void (*pesfs_list_cb)(const char *name, uint32_t size);

/* Wipes and rebuilds the filesystem structures in memory and on disk.
 * Destroys any existing files. */
void pesfs_format(uint32_t total_blocks);

/* Reads the superblock/bitmap/root directory off disk into memory.
 * Returns 1 on a valid existing filesystem, 0 if the magic doesn't match
 * (i.e. this disk has never been formatted, or isn't PESFS). */
int pesfs_mount(void);

/* Creates a file with the given contents. Returns 1 on success, 0 if the
 * root directory is full or there isn't enough contiguous free space. */
int pesfs_create(const char *name, const uint8_t *data, uint32_t size);

/* Reads a file's contents into out_buf (up to max_len bytes). Returns 1 and
 * sets *out_size to the file's real size if found, 0 otherwise. */
int pesfs_read(const char *name, uint8_t *out_buf, uint32_t max_len, uint32_t *out_size);

/* Deletes a file, freeing its blocks. Returns 1 if found and deleted. */
int pesfs_delete(const char *name);

void pesfs_list(pesfs_list_cb cb);

uint32_t pesfs_free_block_count(void);

#endif
