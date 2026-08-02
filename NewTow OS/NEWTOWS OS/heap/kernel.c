#include <stdint.h>
#include "vga.h"
#include "gdt.h"
#include "idt.h"
#include "isr.h"
#include "keyboard.h"
#include "pmm.h"
#include "paging.h"
#include "kheap.h"

#define MULTIBOOT2_BOOTLOADER_MAGIC 0x36d76289

#define HEAP_MAX_FRAMES 256 /* 256 * 4K = 1MB requested; may end up smaller, see below */

void kernel_main(uint32_t magic, uint32_t mb_info_addr) {
    terminal_initialize();

    if (magic != MULTIBOOT2_BOOTLOADER_MAGIC) {
        terminal_setcolor(VGA_LIGHT_RED, VGA_BLACK);
        terminal_write("NEWTOWOS: invalid multiboot2 magic, halting.\n");
        for (;;) { __asm__ volatile ("hlt"); }
    }

    terminal_setcolor(VGA_LIGHT_GREEN, VGA_BLACK);
    terminal_write("NEWTOWOS kernel booted (Stage 5)\n");
    terminal_setcolor(VGA_LIGHT_GREY, VGA_BLACK);
    terminal_write("Multiboot2 handoff OK.\n");

    gdt_install();
    idt_install();
    isr_install();
    irq_install();
    keyboard_install();
    pmm_init(mb_info_addr);
    paging_init();

    uint32_t heap_start = pmm_alloc_frame();
    uint32_t contiguous_frames = 1;
    uint32_t expected_next = heap_start + PMM_FRAME_SIZE;

    /* pmm_alloc_frame() always hands back a genuinely free frame -- unlike
     * assuming the heap can start right after kernel_end, this can't
     * collide with whatever paging_init() just consumed for its page
     * directory/tables. We ask for HEAP_MAX_FRAMES but only trust however
     * many actually come back contiguous; anything else gets handed back. */
    for (uint32_t i = 1; i < HEAP_MAX_FRAMES; i++) {
        uint32_t f = pmm_alloc_frame();
        if (f != expected_next) {
            pmm_free_frame(f);
            break;
        }
        contiguous_frames++;
        expected_next += PMM_FRAME_SIZE;
    }

    uint32_t heap_size = contiguous_frames * PMM_FRAME_SIZE;
    kheap_init(heap_start, heap_size);

    __asm__ volatile ("sti");

    terminal_setcolor(VGA_LIGHT_CYAN, VGA_BLACK);
    terminal_write("GDT/IDT/PIC/keyboard/paging/heap online.\n");

    terminal_setcolor(VGA_LIGHT_GREY, VGA_BLACK);
    terminal_write("Physical memory: ");
    terminal_write_dec(pmm_total_frames() * PMM_FRAME_SIZE / 1024 / 1024);
    terminal_write(" MB total, ");
    terminal_write_dec(pmm_free_frames());
    terminal_write(" / ");
    terminal_write_dec(pmm_total_frames());
    terminal_write(" frames free.\n");

    terminal_write("Heap: ");
    terminal_write_dec(kheap_free_bytes());
    terminal_write(" / ");
    terminal_write_dec(heap_size);
    terminal_write(" bytes free at ");
    terminal_write_hex(heap_start);
    terminal_write("\n");

    /* Live demo: three differently-sized allocations, write through each to
     * prove they're distinct usable memory, then free the middle one and
     * allocate something that should land in exactly its old spot -- proof
     * the first-fit free list is really tracking and reusing freed space. */
    char *a = (char *)kmalloc(64);
    char *b = (char *)kmalloc(128);
    char *c = (char *)kmalloc(32);

    a[0] = 'A';
    b[0] = 'B';
    c[0] = 'C';

    terminal_write("kmalloc(64)  -> "); terminal_write_hex((uint32_t)a);
    terminal_write("  wrote/read '"); terminal_putchar(a[0]); terminal_write("'\n");
    terminal_write("kmalloc(128) -> "); terminal_write_hex((uint32_t)b);
    terminal_write("  wrote/read '"); terminal_putchar(b[0]); terminal_write("'\n");
    terminal_write("kmalloc(32)  -> "); terminal_write_hex((uint32_t)c);
    terminal_write("  wrote/read '"); terminal_putchar(c[0]); terminal_write("'\n");

    uint32_t b_addr = (uint32_t)b;
    kfree(b);
    char *d = (char *)kmalloc(100); /* fits in b's freed 128-byte block */

    terminal_write("kfree(b), then kmalloc(100) -> "); terminal_write_hex((uint32_t)d);
    terminal_write(d == (char *)b_addr ? "  (reused b's freed block, as expected)\n"
                                        : "  (did NOT reuse b's block!)\n");

    terminal_write("Heap free bytes now: ");
    terminal_write_dec(kheap_free_bytes());
    terminal_write("\n");

    terminal_setcolor(VGA_WHITE, VGA_BLACK);
    terminal_write("Type something:\n");

    for (;;) {
        __asm__ volatile ("hlt");
    }
}
