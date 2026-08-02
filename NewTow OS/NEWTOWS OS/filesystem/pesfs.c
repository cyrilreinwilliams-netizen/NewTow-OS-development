#include "pesfs.h"
#include "ata.h"

#define PESFS_MAGIC 0x50455346u /* "PESF" */

#define BITMAP_BLOCKS 8u     /* 8 * 512B * 8 bits/byte = 32768 bits = covers PESFS_TOTAL_BLOCKS exactly */
#define ROOT_DIR_BLOCKS 4u   /* 4 * 512B = 2048 bytes of directory entries */
#define MAX_DIRENTS ((ROOT_DIR_BLOCKS * PESFS_BLOCK_SIZE) / sizeof(pesfs_dirent_t))

_Static_assert(sizeof(pesfs_superblock_t) == PESFS_BLOCK_SIZE,
               "superblock must be exactly one block -- it occupies block 0 alone");

static pesfs_superblock_t sb __attribute__((aligned(4)));
static uint8_t bitmap[BITMAP_BLOCKS * PESFS_BLOCK_SIZE];
static uint8_t root_dir_buf[ROOT_DIR_BLOCKS * PESFS_BLOCK_SIZE];

static inline pesfs_dirent_t *dirents(void) {
    return (pesfs_dirent_t *)root_dir_buf;
}

static inline void bitmap_set(uint32_t block)   { bitmap[block / 8] |= (uint8_t)(1u << (block % 8)); }
static inline void bitmap_clear(uint32_t block) { bitmap[block / 8] &= (uint8_t)~(1u << (block % 8)); }
static inline int  bitmap_test(uint32_t block)  { return bitmap[block / 8] & (uint8_t)(1u << (block % 8)); }

static int streq(const char *a, const char *b) {
    while (*a && *b) {
        if (*a != *b) return 0;
        a++; b++;
    }
    return *a == *b;
}

static void flush_superblock(void) {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Waddress-of-packed-member"
    /* Safe: sb is explicitly aligned(4) above, despite the packed struct
     * type itself reporting alignment 1 to this warning. */
    ata_write_sector(0, (uint16_t *)&sb);
#pragma GCC diagnostic pop
}

static void flush_bitmap(void) {
    for (uint32_t i = 0; i < BITMAP_BLOCKS; i++) {
        ata_write_sector(sb.bitmap_start + i, (uint16_t *)(bitmap + i * PESFS_BLOCK_SIZE));
    }
}

static void flush_root_dir(void) {
    for (uint32_t i = 0; i < ROOT_DIR_BLOCKS; i++) {
        ata_write_sector(sb.root_dir_start + i, (uint16_t *)(root_dir_buf + i * PESFS_BLOCK_SIZE));
    }
}

void pesfs_format(uint32_t total_blocks) {
    sb.magic = PESFS_MAGIC;
    sb.total_blocks = total_blocks;
    sb.bitmap_start = 1;
    sb.bitmap_blocks = BITMAP_BLOCKS;
    sb.root_dir_start = sb.bitmap_start + sb.bitmap_blocks;
    sb.root_dir_blocks = ROOT_DIR_BLOCKS;
    sb.data_start = sb.root_dir_start + sb.root_dir_blocks;

    for (uint32_t i = 0; i < sizeof(bitmap); i++) bitmap[i] = 0;
    for (uint32_t b = 0; b < sb.data_start; b++) bitmap_set(b); /* superblock+bitmap+rootdir are never "free" */

    for (uint32_t i = 0; i < sizeof(root_dir_buf); i++) root_dir_buf[i] = 0; /* used=0 for every entry */

    flush_superblock();
    flush_bitmap();
    flush_root_dir();
}

int pesfs_mount(void) {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Waddress-of-packed-member"
    ata_read_sector(0, (uint16_t *)&sb);
#pragma GCC diagnostic pop
    if (sb.magic != PESFS_MAGIC) {
        return 0;
    }

    for (uint32_t i = 0; i < sb.bitmap_blocks; i++) {
        ata_read_sector(sb.bitmap_start + i, (uint16_t *)(bitmap + i * PESFS_BLOCK_SIZE));
    }
    for (uint32_t i = 0; i < sb.root_dir_blocks; i++) {
        ata_read_sector(sb.root_dir_start + i, (uint16_t *)(root_dir_buf + i * PESFS_BLOCK_SIZE));
    }
    return 1;
}

/* First-fit contiguous run of `count` free blocks. Returns 0 (never a valid
 * data block -- it's always inside the superblock/bitmap/rootdir region) as
 * an unambiguous "no space" sentinel. */
static uint32_t alloc_contiguous(uint32_t count) {
    uint32_t run_start = 0, run_len = 0;

    for (uint32_t b = sb.data_start; b < sb.total_blocks; b++) {
        if (!bitmap_test(b)) {
            if (run_len == 0) run_start = b;
            run_len++;
            if (run_len == count) {
                for (uint32_t i = 0; i < count; i++) bitmap_set(run_start + i);
                return run_start;
            }
        } else {
            run_len = 0;
        }
    }
    return 0;
}

static void free_blocks(uint32_t start, uint32_t count) {
    for (uint32_t i = 0; i < count; i++) bitmap_clear(start + i);
}

int pesfs_create(const char *name, const uint8_t *data, uint32_t size) {
    pesfs_dirent_t *entries = dirents();

    int slot = -1;
    for (uint32_t i = 0; i < MAX_DIRENTS; i++) {
        if (!entries[i].used) { slot = (int)i; break; }
    }
    if (slot < 0) {
        return 0; /* directory full */
    }

    uint32_t blocks_needed = (size + PESFS_BLOCK_SIZE - 1) / PESFS_BLOCK_SIZE;
    if (blocks_needed == 0) blocks_needed = 1; /* even a zero-byte file reserves one block -- simpler than a special case everywhere else */

    uint32_t start = alloc_contiguous(blocks_needed);
    if (start == 0) {
        return 0; /* not enough contiguous free space */
    }

    uint8_t block_buf[PESFS_BLOCK_SIZE];
    uint32_t remaining = size;
    for (uint32_t b = 0; b < blocks_needed; b++) {
        uint32_t chunk = remaining < PESFS_BLOCK_SIZE ? remaining : PESFS_BLOCK_SIZE;
        for (uint32_t i = 0; i < PESFS_BLOCK_SIZE; i++) {
            block_buf[i] = (i < chunk) ? data[b * PESFS_BLOCK_SIZE + i] : 0; /* zero-pad the final partial block */
        }
        ata_write_sector(start + b, (uint16_t *)block_buf);
        remaining -= chunk;
    }

    uint32_t i = 0;
    for (; i < PESFS_NAME_MAX && name[i]; i++) entries[slot].name[i] = name[i];
    entries[slot].name[i] = 0;
    entries[slot].size = size;
    entries[slot].start_block = start;
    entries[slot].used = 1;

    flush_bitmap();
    flush_root_dir();
    return 1;
}

int pesfs_read(const char *name, uint8_t *out_buf, uint32_t max_len, uint32_t *out_size) {
    pesfs_dirent_t *entries = dirents();

    for (uint32_t i = 0; i < MAX_DIRENTS; i++) {
        if (!entries[i].used || !streq(entries[i].name, name)) {
            continue;
        }

        uint32_t size = entries[i].size;
        uint32_t blocks = (size + PESFS_BLOCK_SIZE - 1) / PESFS_BLOCK_SIZE;
        if (blocks == 0) blocks = 1;

        uint8_t block_buf[PESFS_BLOCK_SIZE];
        uint32_t copied = 0;
        for (uint32_t b = 0; b < blocks; b++) {
            ata_read_sector(entries[i].start_block + b, (uint16_t *)block_buf);
            uint32_t chunk = size - copied;
            if (chunk > PESFS_BLOCK_SIZE) chunk = PESFS_BLOCK_SIZE;
            for (uint32_t j = 0; j < chunk && copied < max_len; j++, copied++) {
                out_buf[copied] = block_buf[j];
            }
        }

        if (out_size) *out_size = size;
        return 1;
    }

    return 0;
}

int pesfs_delete(const char *name) {
    pesfs_dirent_t *entries = dirents();

    for (uint32_t i = 0; i < MAX_DIRENTS; i++) {
        if (!entries[i].used || !streq(entries[i].name, name)) {
            continue;
        }

        uint32_t blocks = (entries[i].size + PESFS_BLOCK_SIZE - 1) / PESFS_BLOCK_SIZE;
        if (blocks == 0) blocks = 1;

        free_blocks(entries[i].start_block, blocks);
        entries[i].used = 0;

        flush_bitmap();
        flush_root_dir();
        return 1;
    }

    return 0;
}

void pesfs_list(pesfs_list_cb cb) {
    pesfs_dirent_t *entries = dirents();
    for (uint32_t i = 0; i < MAX_DIRENTS; i++) {
        if (entries[i].used) {
            cb(entries[i].name, entries[i].size);
        }
    }
}

uint32_t pesfs_free_block_count(void) {
    uint32_t free_count = 0;
    for (uint32_t b = sb.data_start; b < sb.total_blocks; b++) {
        if (!bitmap_test(b)) free_count++;
    }
    return free_count;
}
