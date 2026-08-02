#ifndef NEWTOWOS_KHEAP_H
#define NEWTOWOS_KHEAP_H

#include <stdint.h>

/* start/size describe a range that must already be identity-mapped (paging)
 * and reserved in the PMM (pmm_reserve_region) before calling this. */
void kheap_init(uint32_t start, uint32_t size);

void *kmalloc(uint32_t size);
void kfree(void *ptr);

uint32_t kheap_free_bytes(void);
uint32_t kheap_used_bytes(void);

#endif
