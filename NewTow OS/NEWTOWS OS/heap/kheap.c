#include "kheap.h"

#define ALIGNMENT 8u
#define ALIGN_UP(x) (((x) + (ALIGNMENT - 1)) & ~(uint32_t)(ALIGNMENT - 1))

/* Every allocation, free or in-use, is prefixed by one of these. size is the
 * usable data area that follows the header, not including the header itself. */
typedef struct heap_block {
    uint32_t size;
    uint8_t free;
    struct heap_block *next;
} heap_block_t;

#define HEADER_SIZE ((uint32_t)sizeof(heap_block_t))

/* Don't bother splitting a block if the leftover sliver would be too small
 * to ever satisfy a real allocation -- a free block smaller than this is
 * just wasted fragmentation with extra bookkeeping overhead. */
#define MIN_SPLIT_SIZE 16u

static heap_block_t *heap_head;

void kheap_init(uint32_t start, uint32_t size) {
    heap_head = (heap_block_t *)start;
    heap_head->size = size - HEADER_SIZE;
    heap_head->free = 1;
    heap_head->next = 0;
}

void *kmalloc(uint32_t size) {
    size = ALIGN_UP(size);

    for (heap_block_t *block = heap_head; block; block = block->next) {
        if (!block->free || block->size < size) {
            continue;
        }

        uint32_t remaining = block->size - size;
        if (remaining > HEADER_SIZE + MIN_SPLIT_SIZE) {
            heap_block_t *new_block = (heap_block_t *)((uint8_t *)block + HEADER_SIZE + size);
            new_block->size = remaining - HEADER_SIZE;
            new_block->free = 1;
            new_block->next = block->next;

            block->size = size;
            block->next = new_block;
        }

        block->free = 0;
        return (uint8_t *)block + HEADER_SIZE;
    }

    return 0; /* out of heap space; growing the heap dynamically is a later improvement */
}

void kfree(void *ptr) {
    if (!ptr) {
        return;
    }

    heap_block_t *block = (heap_block_t *)((uint8_t *)ptr - HEADER_SIZE);
    block->free = 1;

    /* Merge adjacent free blocks so freeing memory doesn't leave the heap
     * permanently fragmented into slivers. */
    for (heap_block_t *cur = heap_head; cur && cur->next; ) {
        uint8_t *cur_end = (uint8_t *)cur + HEADER_SIZE + cur->size;
        if (cur->free && cur->next->free && cur_end == (uint8_t *)cur->next) {
            cur->size += HEADER_SIZE + cur->next->size;
            cur->next = cur->next->next;
            /* stay on cur -- it may now be adjacent to a new next, try again */
        } else {
            cur = cur->next;
        }
    }
}

uint32_t kheap_free_bytes(void) {
    uint32_t total = 0;
    for (heap_block_t *block = heap_head; block; block = block->next) {
        if (block->free) total += block->size;
    }
    return total;
}

uint32_t kheap_used_bytes(void) {
    uint32_t total = 0;
    for (heap_block_t *block = heap_head; block; block = block->next) {
        if (!block->free) total += block->size;
    }
    return total;
}
