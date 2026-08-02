#include <stdint.h>
#include "vga.h"
#include "gdt.h"
#include "idt.h"
#include "isr.h"
#include "keyboard.h"

#define MULTIBOOT2_BOOTLOADER_MAGIC 0x36d76289

void kernel_main(uint32_t magic, uint32_t mb_info_addr) {
    (void)mb_info_addr; /* not parsed yet — Stage 3 will walk this for the memory map */

    terminal_initialize();

    if (magic != MULTIBOOT2_BOOTLOADER_MAGIC) {
        terminal_setcolor(VGA_LIGHT_RED, VGA_BLACK);
        terminal_write("NEWTOWOS: invalid multiboot2 magic, halting.\n");
        for (;;) { __asm__ volatile ("hlt"); }
    }

    terminal_setcolor(VGA_LIGHT_GREEN, VGA_BLACK);
    terminal_write("NEWTOWOS kernel booted (Stage 2)\n");
    terminal_setcolor(VGA_LIGHT_GREY, VGA_BLACK);
    terminal_write("Multiboot2 handoff OK.\n");

    gdt_install();
    idt_install();
    isr_install();
    irq_install();
    keyboard_install();

    __asm__ volatile ("sti");

    terminal_setcolor(VGA_LIGHT_CYAN, VGA_BLACK);
    terminal_write("GDT/IDT/PIC/keyboard online. Type something:\n");
    terminal_setcolor(VGA_WHITE, VGA_BLACK);

    for (;;) {
        __asm__ volatile ("hlt");
    }
}
