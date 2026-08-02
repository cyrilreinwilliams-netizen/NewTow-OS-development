#include <stdint.h>
#include "vga.h"

#define MULTIBOOT2_BOOTLOADER_MAGIC 0x36d76289

void kernel_main(uint32_t magic, uint32_t mb_info_addr) {
    (void)mb_info_addr; /* not parsed yet — Stage 2 will walk this for the memory map */

    terminal_initialize();

    if (magic != MULTIBOOT2_BOOTLOADER_MAGIC) {
        terminal_setcolor(VGA_LIGHT_RED, VGA_BLACK);
        terminal_write("NEWTOWOS: invalid multiboot2 magic, halting.\n");
        for (;;) { __asm__ volatile ("hlt"); }
    }

    terminal_setcolor(VGA_LIGHT_GREEN, VGA_BLACK);
    terminal_write("NEWTOWOS kernel booted (Stage 1)\n");
    terminal_setcolor(VGA_LIGHT_GREY, VGA_BLACK);
    terminal_write("Multiboot2 handoff OK.\n");
    terminal_write("Next: GDT/IDT, physical memory manager, paging.\n");

    for (;;) {
        __asm__ volatile ("hlt");
    }
}
