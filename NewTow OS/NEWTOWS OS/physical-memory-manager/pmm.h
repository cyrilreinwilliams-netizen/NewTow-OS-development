#ifndef NEWTOWOS_PMM_H
#define NEWTOWOS_PMM_H

#include <stdint.h>

#define PMM_FRAME_SIZE 4096

/* Parses the multiboot2 memory map at mb_info_addr and builds the frame
 * allocator. Must run before anything calls pmm_alloc_frame(). */
void pmm_init(uint32_t mb_info_addr);

/* Returns the physical address of a free 4K frame (and marks it used), or
 * 0 if none remain. 0 is never a valid returned frame — it's permanently
 * marked used because it makes for an unambiguous "out of memory" sentinel. */
uint32_t pmm_alloc_frame(void);

void pmm_free_frame(uint32_t frame_addr);

uint32_t pmm_total_frames(void);
uint32_t pmm_free_frames(void);

#endif
