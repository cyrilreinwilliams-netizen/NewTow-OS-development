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
#include "pes.h"
#include "pes_blobs.h"
#include "pci.h"
#include "uhci.h"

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
    terminal_write("NEWTOWOS kernel booted (Stage 7)\n");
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

    /* --- .pes loader demo --- */
    terminal_setcolor(VGA_LIGHT_CYAN, VGA_BLACK);
    terminal_write("\nSetting up .pes test files...\n");
    terminal_setcolor(VGA_LIGHT_GREY, VGA_BLACK);

    uint32_t dummy_size;
    if (!pesfs_file_size("hello.pes", &dummy_size)) {
        pesfs_create("hello.pes", hello_pes_bytes, hello_pes_bytes_len);
        terminal_write("Created hello.pes (a real loadable program).\n");
    }
    if (!pesfs_file_size("encrypted.pes", &dummy_size)) {
        pesfs_create("encrypted.pes", encrypted_pes_bytes, encrypted_pes_bytes_len);
        terminal_write("Created encrypted.pes (deliberately high-entropy payload,\n");
        terminal_write("to test the encrypted-file security check).\n");
    }

    terminal_write("\nRunning hello.pes...\n");
    volatile uint32_t *proof_addr = (volatile uint32_t *)0x90000;
    *proof_addr = 0; /* clear any stale value before running, so a match below is meaningful */
    pes_result_t r1 = pes_exec("hello.pes");
    terminal_write("  Result: ");
    terminal_write(pes_result_string(r1));
    terminal_write("\n  Proof-of-execution value at 0x90000: ");
    terminal_write_hex(*proof_addr);
    terminal_write(*proof_addr == 0xC0DEC0DE ? " (matches -- the loaded code really ran)\n"
                                              : " (no match -- did NOT run as expected)\n");

    terminal_write("\nRunning encrypted.pes...\n");
    pes_result_t r2 = pes_exec("encrypted.pes");
    terminal_write("  Result: ");
    terminal_write(pes_result_string(r2));
    terminal_write("\n");

    terminal_write("encrypted.pes still on disk? ");
    terminal_write(pesfs_file_size("encrypted.pes", &dummy_size) ? "YES (unexpected!)\n" : "no -- deleted as expected.\n");

    terminal_setcolor(VGA_LIGHT_CYAN, VGA_BLACK);
    terminal_write("\nScanning PCI bus for a USB (UHCI) controller...\n");
    terminal_setcolor(VGA_LIGHT_GREY, VGA_BLACK);

    pci_device_t uhci_dev;
    if (pci_find_device(0x0C, 0x03, 0x00, &uhci_dev)) {
        terminal_write("Found UHCI controller at bus ");
        terminal_write_dec(uhci_dev.bus);
        terminal_write(" slot ");
        terminal_write_dec(uhci_dev.slot);
        terminal_write(" func ");
        terminal_write_dec(uhci_dev.func);
        terminal_write("\n  vendor:device = ");
        terminal_write_hex(uhci_dev.vendor_id);
        terminal_write(":");
        terminal_write_hex(uhci_dev.device_id);
        terminal_write("\n  BAR4 (I/O base) = ");
        terminal_write_hex(uhci_dev.bar[4]);
        terminal_write("\n");

        uint16_t io_base = (uint16_t)(uhci_dev.bar[4] & ~0x3u);
        uhci_init(io_base);
        terminal_write("UHCI controller initialized at I/O base ");
        terminal_write_hex(io_base);
        terminal_write("\n");

        int found_any_device = 0;
        int found_required_device = 0;

        /* This is the actual security requirement from the project spec:
         * NEWTOWOS only continues booting if a specific USB WiFi adapter is
         * plugged in. These IDs are a stand-in for testing purposes -- swap
         * them for your real adapter's actual vendor/product ID (found via
         * `lsusb` on the machine it's plugged into, or by reading it back
         * with this same code) before relying on this for anything real. */
        const uint16_t REQUIRED_VENDOR_ID = 0x0627;
        const uint16_t REQUIRED_PRODUCT_ID = 0x0001;

        for (int port = 0; port < UHCI_MAX_PORTS; port++) {
            terminal_write("Port ");
            terminal_write_dec((uint32_t)port);
            terminal_write(": ");

            if (!uhci_port_connected(port)) {
                terminal_write("nothing connected\n");
                continue;
            }

            terminal_write("device connected, resetting... ");
            if (!uhci_reset_port(port)) {
                terminal_write("reset failed / port didn't enable\n");
                continue;
            }
            terminal_write("enabled. ");

            usb_device_descriptor_t desc;
            if (uhci_get_device_descriptor(port, &desc)) {
                found_any_device = 1;
                terminal_write("GET_DESCRIPTOR ok:\n    vendor=");
                terminal_write_hex(desc.vendor_id);
                terminal_write(" product=");
                terminal_write_hex(desc.product_id);
                terminal_write(" class=");
                terminal_write_hex(desc.device_class);
                terminal_write("\n");

                if (desc.vendor_id == REQUIRED_VENDOR_ID && desc.product_id == REQUIRED_PRODUCT_ID) {
                    found_required_device = 1;
                }
            } else {
                terminal_write("GET_DESCRIPTOR failed\n");
            }
        }

        if (!found_any_device) {
            terminal_setcolor(VGA_LIGHT_RED, VGA_BLACK);
            terminal_write("\nNo USB device successfully identified.\n");
            terminal_setcolor(VGA_LIGHT_GREY, VGA_BLACK);
        }

        terminal_write("\nRequired device (vendor=");
        terminal_write_hex(REQUIRED_VENDOR_ID);
        terminal_write(" product=");
        terminal_write_hex(REQUIRED_PRODUCT_ID);
        terminal_write(")... ");

        if (!found_required_device) {
            terminal_setcolor(VGA_LIGHT_RED, VGA_BLACK);
            terminal_write("NOT FOUND.\n");
            terminal_write("NEWTOWOS requires this specific USB adapter to be present. Halting.\n");
            terminal_setcolor(VGA_LIGHT_GREY, VGA_BLACK);
            for (;;) { __asm__ volatile ("cli; hlt"); }
        }

        terminal_setcolor(VGA_LIGHT_GREEN, VGA_BLACK);
        terminal_write("FOUND. Continuing boot.\n");
        terminal_setcolor(VGA_LIGHT_GREY, VGA_BLACK);
    } else {
        terminal_setcolor(VGA_LIGHT_RED, VGA_BLACK);
        terminal_write("No UHCI controller found -- cannot verify required USB device. Halting.\n");
        terminal_setcolor(VGA_LIGHT_GREY, VGA_BLACK);
        for (;;) { __asm__ volatile ("cli; hlt"); }
    }

    terminal_setcolor(VGA_WHITE, VGA_BLACK);
    terminal_write("\nType something:\n");

    for (;;) {
        __asm__ volatile ("hlt");
    }
}
