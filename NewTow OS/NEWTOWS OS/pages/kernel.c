#include <stdint.h>
#include "vga.h"
#include "gdt.h"
#include "idt.h"
#include "isr.h"
#include "keyboard.h"
#include "pmm.h"
#include "paging.h"

#define MULTIBOOT2_BOOTLOADER_MAGIC 0x36d76289

void kernel_main(uint32_t magic, uint32_t mb_info_addr) {
    terminal_initialize();

    if (magic != MULTIBOOT2_BOOTLOADER_MAGIC) {
        terminal_setcolor(VGA_LIGHT_RED, VGA_BLACK);
        terminal_write("NEWTOWOS: invalid multiboot2 magic, halting.\n");
        for (;;) { __asm__ volatile ("hlt"); }
    }

    terminal_setcolor(VGA_LIGHT_GREEN, VGA_BLACK);
    terminal_write("NEWTOWOS kernel booted (Stage 4)\n");
    terminal_setcolor(VGA_LIGHT_GREY, VGA_BLACK);
    terminal_write("Multiboot2 handoff OK.\n");

    gdt_install();
    idt_install();
    isr_install();
    irq_install();
    keyboard_install();
    pmm_init(mb_info_addr);
    paging_init();

    __asm__ volatile ("sti");

    terminal_setcolor(VGA_LIGHT_CYAN, VGA_BLACK);
    terminal_write("GDT/IDT/PIC/keyboard/paging online.\n");

    terminal_setcolor(VGA_LIGHT_GREY, VGA_BLACK);
    terminal_write("Physical memory: ");
    terminal_write_dec(pmm_total_frames() * PMM_FRAME_SIZE / 1024 / 1024);
    terminal_write(" MB total, ");
    terminal_write_dec(pmm_free_frames());
    terminal_write(" / ");
    terminal_write_dec(pmm_total_frames());
    terminal_write(" frames free.\n");

    /* Live demo: allocate two physical frames, write through their
     * identity-mapped virtual addresses, read the values back. If paging
     * is set up correctly, virtual address N reads/writes physical frame N
     * transparently -- this only works if the mapping is actually live. */
    uint32_t f1 = pmm_alloc_frame();
    uint32_t f2 = pmm_alloc_frame();

    volatile uint32_t *p1 = (volatile uint32_t *)f1;
    volatile uint32_t *p2 = (volatile uint32_t *)f2;
    *p1 = 0xCAFEBABE;
    *p2 = 0xDEADC0DE;

    terminal_write("Wrote 0xCAFEBABE to frame at ");
    terminal_write_hex(f1);
    terminal_write(", read back ");
    terminal_write_hex(*p1);
    terminal_write("\n");
    terminal_write("Wrote 0xDEADC0DE to frame at ");
    terminal_write_hex(f2);
    terminal_write(", read back ");
    terminal_write_hex(*p2);
    terminal_write("\n");

    pmm_free_frame(f1);
    pmm_free_frame(f2);

    terminal_setcolor(VGA_WHITE, VGA_BLACK);
    terminal_write("Type something:\n");

    for (;;) {
        __asm__ volatile ("hlt");
    }
}
