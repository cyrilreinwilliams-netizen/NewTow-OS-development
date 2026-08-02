#include <stdint.h>
#include "paging.h"
#include "pmm.h"
#include "isr.h"
#include "vga.h"

#define PAGE_PRESENT 0x1u
#define PAGE_RW      0x2u

#define PAGE_TABLE_ENTRIES 1024
#define PAGE_DIR_ENTRIES   1024
#define PAGE_SIZE          4096u
#define TABLE_COVERS_BYTES (PAGE_TABLE_ENTRIES * PAGE_SIZE) /* 4MB per table */

/* How much physical memory to identity-map up front. 16MB comfortably covers
 * the kernel image, the PMM bitmap, and headroom for the page tables this
 * function itself allocates -- revisit this once the heap/process loader
 * need more than that mapped. */
#define IDENTITY_MAP_MB 16

/* Physical address of the page directory, kept so paging_enable (asm) can
 * load it into CR3. Identity mapping means physical == virtual for
 * anything we set up here, so treating this as a regular pointer is safe. */
static uint32_t *page_directory;

/* Defined in src/arch/paging_asm.s */
extern void paging_enable(uint32_t page_directory_phys);

static void page_fault_handler(registers_t *regs) {
    uint32_t faulting_address;
    __asm__ volatile ("mov %%cr2, %0" : "=r"(faulting_address));

    int present  = regs->err_code & 0x1;
    int rw       = regs->err_code & 0x2;
    int user     = regs->err_code & 0x4;

    terminal_setcolor(VGA_LIGHT_RED, VGA_BLACK);
    terminal_write("\nPAGE FAULT at address ");
    terminal_write_hex(faulting_address);
    terminal_write(" (");
    terminal_write(present ? "protection violation" : "page not present");
    terminal_write(", ");
    terminal_write(rw ? "write" : "read");
    terminal_write(", ");
    terminal_write(user ? "user mode" : "kernel mode");
    terminal_write(") -- halted.\n");
    terminal_setcolor(VGA_LIGHT_GREY, VGA_BLACK);

    for (;;) {
        __asm__ volatile ("cli; hlt");
    }
}

void paging_init(void) {
    uint32_t pd_phys = pmm_alloc_frame();
    page_directory = (uint32_t *)pd_phys;

    for (int i = 0; i < PAGE_DIR_ENTRIES; i++) {
        page_directory[i] = 0; /* not present */
    }

    uint32_t num_tables = (IDENTITY_MAP_MB * 1024u * 1024u) / TABLE_COVERS_BYTES;

    for (uint32_t t = 0; t < num_tables; t++) {
        uint32_t pt_phys = pmm_alloc_frame();
        uint32_t *table = (uint32_t *)pt_phys;

        for (uint32_t i = 0; i < PAGE_TABLE_ENTRIES; i++) {
            uint32_t frame_addr = t * TABLE_COVERS_BYTES + i * PAGE_SIZE;
            table[i] = frame_addr | PAGE_PRESENT | PAGE_RW;
        }

        page_directory[t] = pt_phys | PAGE_PRESENT | PAGE_RW;
    }

    register_interrupt_handler(14, page_fault_handler); /* vector 14 = page fault */

    paging_enable(pd_phys);
}
