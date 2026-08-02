#include <stdint.h>
#include "vga.h"
#include "gdt.h"
#include "idt.h"
#include "isr.h"
#include "keyboard.h"
#include "pmm.h"

#define MULTIBOOT2_BOOTLOADER_MAGIC 0x36d76289

/* No printf yet -- just enough to print an unsigned decimal number. */
static void print_uint(uint32_t n) {
    char buf[11];
    int i = 10;
    buf[i--] = '\0';
    if (n == 0) {
        terminal_write("0");
        return;
    }
    while (n > 0 && i >= 0) {
        buf[i--] = (char)('0' + (n % 10));
        n /= 10;
    }
    terminal_write(&buf[i + 1]);
}

void kernel_main(uint32_t magic, uint32_t mb_info_addr) {
    terminal_initialize();

    if (magic != MULTIBOOT2_BOOTLOADER_MAGIC) {
        terminal_setcolor(VGA_LIGHT_RED, VGA_BLACK);
        terminal_write("NEWTOWOS: invalid multiboot2 magic, halting.\n");
        for (;;) { __asm__ volatile ("hlt"); }
    }

    terminal_setcolor(VGA_LIGHT_GREEN, VGA_BLACK);
    terminal_write("NEWTOWOS kernel booted (Stage 3)\n");
    terminal_setcolor(VGA_LIGHT_GREY, VGA_BLACK);
    terminal_write("Multiboot2 handoff OK.\n");

    gdt_install();
    idt_install();
    isr_install();
    irq_install();
    keyboard_install();
    pmm_init(mb_info_addr);

    __asm__ volatile ("sti");

    terminal_setcolor(VGA_LIGHT_CYAN, VGA_BLACK);
    terminal_write("GDT/IDT/PIC/keyboard online.\n");

    terminal_setcolor(VGA_LIGHT_GREY, VGA_BLACK);
    terminal_write("Physical memory: ");
    print_uint(pmm_total_frames() * PMM_FRAME_SIZE / 1024 / 1024);
    terminal_write(" MB total, ");
    print_uint(pmm_free_frames());
    terminal_write(" / ");
    print_uint(pmm_total_frames());
    terminal_write(" frames free.\n");

    /* Quick live demo: allocate two frames, show their addresses differ and
     * are both frame-aligned, then free one and show the free count recover. */
    uint32_t f1 = pmm_alloc_frame();
    uint32_t f2 = pmm_alloc_frame();
    terminal_write("Allocated frame 1 at physical addr ");
    print_uint(f1); /* decimal is fine for a smoke test; hex printer comes later */
    terminal_write(", frame 2 at ");
    print_uint(f2);
    terminal_write("\n");
    pmm_free_frame(f1);
    terminal_write("Freed frame 1. Free frames now: ");
    print_uint(pmm_free_frames());
    terminal_write("\n");

    terminal_setcolor(VGA_WHITE, VGA_BLACK);
    terminal_write("Type something:\n");

    for (;;) {
        __asm__ volatile ("hlt");
    }
}
