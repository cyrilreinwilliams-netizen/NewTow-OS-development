#include "vga.h"

static const uint32_t VGA_WIDTH = 80;
static const uint32_t VGA_HEIGHT = 25;

static uint16_t *const VGA_MEMORY = (uint16_t *)0xB8000;

static uint32_t term_row;
static uint32_t term_col;
static uint8_t term_color;
static uint16_t *term_buffer;

static inline uint8_t vga_entry_color(enum vga_color fg, enum vga_color bg) {
    return (uint8_t)fg | (uint8_t)(bg << 4);
}

static inline uint16_t vga_entry(unsigned char c, uint8_t color) {
    return (uint16_t)c | ((uint16_t)color << 8);
}

void terminal_initialize(void) {
    term_row = 0;
    term_col = 0;
    term_color = vga_entry_color(VGA_LIGHT_GREEN, VGA_BLACK); /* Kali-ish green-on-black */
    term_buffer = VGA_MEMORY;

    for (uint32_t y = 0; y < VGA_HEIGHT; y++) {
        for (uint32_t x = 0; x < VGA_WIDTH; x++) {
            term_buffer[y * VGA_WIDTH + x] = vga_entry(' ', term_color);
        }
    }
}

void terminal_setcolor(uint8_t fg, uint8_t bg) {
    term_color = vga_entry_color((enum vga_color)fg, (enum vga_color)bg);
}

static void terminal_scroll(void) {
    for (uint32_t y = 1; y < VGA_HEIGHT; y++) {
        for (uint32_t x = 0; x < VGA_WIDTH; x++) {
            term_buffer[(y - 1) * VGA_WIDTH + x] = term_buffer[y * VGA_WIDTH + x];
        }
    }
    for (uint32_t x = 0; x < VGA_WIDTH; x++) {
        term_buffer[(VGA_HEIGHT - 1) * VGA_WIDTH + x] = vga_entry(' ', term_color);
    }
    term_row = VGA_HEIGHT - 1;
}

void terminal_putchar(char c) {
    if (c == '\n') {
        term_col = 0;
        term_row++;
    } else {
        term_buffer[term_row * VGA_WIDTH + term_col] = vga_entry((unsigned char)c, term_color);
        if (++term_col == VGA_WIDTH) {
            term_col = 0;
            term_row++;
        }
    }

    if (term_row >= VGA_HEIGHT) {
        terminal_scroll();
    }
}

void terminal_write_len(const char *data, uint32_t size) {
    for (uint32_t i = 0; i < size; i++) {
        terminal_putchar(data[i]);
    }
}

void terminal_write(const char *data) {
    uint32_t len = 0;
    while (data[len]) len++;
    terminal_write_len(data, len);
}

void terminal_write_dec(uint32_t n) {
    char digits[10]; /* 2^32 - 1 is 10 digits */
    uint32_t count = 0;

    if (n == 0) {
        terminal_putchar('0');
        return;
    }

    while (n > 0) {
        digits[count++] = (char)('0' + (n % 10));
        n /= 10;
    }

    while (count > 0) {
        terminal_putchar(digits[--count]);
    }
}
