#include <stdint.h>
#include "vga.h"
#include "gdt.h"
#include "idt.h"
#include "isr.h"
#include "keyboard.h"
#include "pmm.h"
#include "paging.h"
#include "kheap.h"
#include "ata.h"
#include "pesfs.h"

#define MULTIBOOT2_BOOTLOADER_MAGIC 0x36d76289

#define HEAP_MAX_FRAMES 256 /* 256 * 4K = 1MB requested; may end up smaller, see README */

static uint32_t str_len(const char *s) {
    uint32_t n = 0;
    while (s[n]) n++;
    return n;
}

static void list_file_cb(const char *name, uint32_t size) {
    terminal_write("  ");
    terminal_write(name);
    terminal_write(" (");
    terminal_write_dec(size);
    terminal_write(" bytes)\n");
}

void kernel_main(uint32_t magic, uint32_t mb_info_addr) {
    terminal_initialize();

    if (magic != MULTIBOOT2_BOOTLOADER_MAGIC) {
        terminal_setcolor(VGA_LIGHT_RED, VGA_BLACK);
        terminal_write("NEWTOWOS: invalid multiboot2 magic, halting.\n");
        for (;;) { __asm__ volatile ("hlt"); }
    }

    terminal_setcolor(VGA_LIGHT_GREEN, VGA_BLACK);
    terminal_write("NEWTOWOS kernel booted (Stage 6)\n");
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
    terminal_write("Memory: ");
    terminal_write_dec(pmm_free_frames());
    terminal_write("/");
    terminal_write_dec(pmm_total_frames());
    terminal_write(" frames free, heap ");
    terminal_write_dec(heap_size / 1024);
    terminal_write(" KB.\n");

    terminal_setcolor(VGA_LIGHT_CYAN, VGA_BLACK);
    terminal_write("\nMounting PESFS on primary ATA disk...\n");
    terminal_setcolor(VGA_LIGHT_GREY, VGA_BLACK);

    if (!pesfs_mount()) {
        terminal_write("No filesystem found -- formatting disk.\n");
        pesfs_format(PESFS_TOTAL_BLOCKS);
    } else {
        terminal_write("Existing PESFS filesystem found and mounted.\n");
    }

    terminal_write("Files on disk:\n");
    pesfs_list(list_file_cb);

    uint8_t read_buf[256];
    uint32_t read_size = 0;

    if (pesfs_read("hello.txt", read_buf, sizeof(read_buf), &read_size)) {
        terminal_write("hello.txt already exists. Contents: \"");
        terminal_write_len((const char *)read_buf, read_size);
        terminal_write("\"\n");
    } else {
        const char *msg = "Hello from NEWTOWOS persistent storage!";
        terminal_write("hello.txt not found -- creating it.\n");
        pesfs_create("hello.txt", (const uint8_t *)msg, str_len(msg));
    }

    terminal_write("Files on disk now:\n");
    pesfs_list(list_file_cb);

    terminal_write("Free blocks: ");
    terminal_write_dec(pesfs_free_block_count());
    terminal_write(" / ");
    terminal_write_dec(PESFS_TOTAL_BLOCKS);
    terminal_write("\n");

    terminal_setcolor(VGA_WHITE, VGA_BLACK);
    terminal_write("Type something:\n");

    for (;;) {
        __asm__ volatile ("hlt");
    }
}
