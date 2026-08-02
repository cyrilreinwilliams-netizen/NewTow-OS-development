#include "pmm.h"
#include "multiboot2.h"

/* Bitmap sized to cover a full 4GB address space at 4K frames, regardless
 * of how much RAM is actually detected -- unused tail stays permanently
 * marked "used" so it's simply never handed out. Lives in .bss, so it
 * costs no file space; the linker places it before the kernel_end symbol
 * we rely on below. */
#define PMM_MAX_FRAMES (1024 * 1024)
#define PMM_BITMAP_BYTES (PMM_MAX_FRAMES / 8)

static uint8_t bitmap[PMM_BITMAP_BYTES];
static uint32_t total_frames = 0;
static uint32_t used_frames = 0;

/* Linker symbol from linker.ld -- its ADDRESS (not its value) is the first
 * byte after the entire kernel image, including this very bitmap. */
extern uint32_t kernel_end;

static inline void bitmap_set(uint32_t frame) {
    bitmap[frame / 8] |= (uint8_t)(1u << (frame % 8));
}
static inline void bitmap_clear(uint32_t frame) {
    bitmap[frame / 8] &= (uint8_t)~(1u << (frame % 8));
}
static inline int bitmap_test(uint32_t frame) {
    return bitmap[frame / 8] & (uint8_t)(1u << (frame % 8));
}

static void mark_region_used(uint32_t addr, uint32_t len) {
    uint32_t start_frame = addr / PMM_FRAME_SIZE;
    uint32_t end_frame = (addr + len + PMM_FRAME_SIZE - 1) / PMM_FRAME_SIZE;
    for (uint32_t f = start_frame; f < end_frame && f < PMM_MAX_FRAMES; f++) {
        if (!bitmap_test(f)) used_frames++;
        bitmap_set(f);
    }
}

static void mark_region_free(uint32_t addr, uint32_t len) {
    uint32_t start_frame = addr / PMM_FRAME_SIZE;
    uint32_t end_frame = (addr + len) / PMM_FRAME_SIZE; /* floor: don't free a partial trailing frame */
    for (uint32_t f = start_frame; f < end_frame && f < PMM_MAX_FRAMES; f++) {
        if (bitmap_test(f)) used_frames--;
        bitmap_clear(f);
    }
}

void pmm_init(uint32_t mb_info_addr) {
    /* Start pessimistic: nothing is free until the memory map says so. */
    for (uint32_t i = 0; i < PMM_BITMAP_BYTES; i++) bitmap[i] = 0xFF;
    used_frames = PMM_MAX_FRAMES;
    total_frames = 0;

    struct multiboot_tag *tag = (struct multiboot_tag *)(mb_info_addr + 8); /* skip total_size+reserved header */
    uint32_t highest_addr = 0;

    while (tag->type != MULTIBOOT_TAG_TYPE_END) {
        if (tag->type == MULTIBOOT_TAG_TYPE_MMAP) {
            struct multiboot_tag_mmap *mmap_tag = (struct multiboot_tag_mmap *)tag;
            uint8_t *entry_ptr = (uint8_t *)mmap_tag->entries;
            uint8_t *entries_end = (uint8_t *)tag + tag->size;

            while (entry_ptr < entries_end) {
                struct multiboot_mmap_entry *entry = (struct multiboot_mmap_entry *)entry_ptr;

                if (entry->type == MULTIBOOT_MEMORY_AVAILABLE && entry->addr < 0xFFFFFFFFULL) {
                    uint32_t addr = (uint32_t)entry->addr;
                    uint64_t len64 = entry->len;
                    if (entry->addr + len64 > 0xFFFFFFFFULL) {
                        len64 = 0xFFFFFFFFULL - entry->addr; /* clamp to 32-bit range */
                    }
                    uint32_t len = (uint32_t)len64;

                    mark_region_free(addr, len);

                    uint32_t end = addr + len;
                    if (end > highest_addr) highest_addr = end;
                }

                entry_ptr += mmap_tag->entry_size; /* NOT sizeof(entry) -- spec allows larger stride */
            }
        }

        tag = (struct multiboot_tag *)((uint8_t *)tag + ((tag->size + 7) & ~7u)); /* tags are 8-byte aligned */
    }

    total_frames = highest_addr / PMM_FRAME_SIZE;
    if (total_frames > PMM_MAX_FRAMES) total_frames = PMM_MAX_FRAMES;

    /* Reclaim-proof regions regardless of what the memory map claims:
     * the first 1MB (BIOS/IVT/VGA text buffer/etc.) and the entire kernel
     * image including this bitmap (0x100000 up to kernel_end). Marking
     * either "available" would let the allocator hand out memory we're
     * actively standing on. */
    mark_region_used(0x0, 0x100000);
    mark_region_used(0x100000, ((uint32_t)&kernel_end) - 0x100000);

    /* Frame 0 stays permanently reserved even if something above cleared
     * it, so pmm_alloc_frame() can use address 0 as an unambiguous
     * "allocation failed" sentinel. */
    bitmap_set(0);

    /* used_frames was tracked incrementally above, but that tally spans the
     * full 4GB bitmap while total_frames only covers real detected RAM --
     * recompute it directly by scanning just the real range, so the two
     * stay in the same scope and pmm_free_frames() can't underflow. */
    used_frames = 0;
    for (uint32_t f = 0; f < total_frames; f++) {
        if (bitmap_test(f)) used_frames++;
    }
}

uint32_t pmm_alloc_frame(void) {
    for (uint32_t f = 1; f < total_frames; f++) { /* frame 0 is permanently reserved, start at 1 */
        if (!bitmap_test(f)) {
            bitmap_set(f);
            used_frames++;
            return f * PMM_FRAME_SIZE;
        }
    }
    return 0; /* out of memory */
}

void pmm_free_frame(uint32_t frame_addr) {
    uint32_t frame = frame_addr / PMM_FRAME_SIZE;
    if (frame == 0 || frame >= total_frames) return;
    if (bitmap_test(frame)) {
        bitmap_clear(frame);
        used_frames--;
    }
}

uint32_t pmm_total_frames(void) { return total_frames; }
uint32_t pmm_free_frames(void) { return total_frames - used_frames; }

void pmm_reserve_region(uint32_t addr, uint32_t len) {
    mark_region_used(addr, len);
}
