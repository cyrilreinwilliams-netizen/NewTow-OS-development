#include <stdint.h>
#include "keyboard.h"
#include "isr.h"
#include "io.h"
#include "vga.h"

/*
 * PS/2 keyboard, scancode set 1, US QWERTY, unshifted only for now.
 * Index = scancode, value = ASCII (0 means "no printable character yet" —
 * covers releases, modifier keys, F-keys, and keypad keys we haven't wired
 * up). Bit 7 of the scancode (0x80) marks a key release, handled separately
 * below before this table is even consulted.
 */
static const char scancode_ascii[128] = {
    /* 0x00 */ 0,    27,  '1', '2', '3', '4', '5', '6',
    /* 0x08 */ '7',  '8', '9', '0', '-', '=', '\b','\t',
    /* 0x10 */ 'q',  'w', 'e', 'r', 't', 'y', 'u', 'i',
    /* 0x18 */ 'o',  'p', '[', ']', '\n',0,   'a', 's',
    /* 0x20 */ 'd',  'f', 'g', 'h', 'j', 'k', 'l', ';',
    /* 0x28 */ '\'', '`', 0,   '\\','z', 'x', 'c', 'v',
    /* 0x30 */ 'b',  'n', 'm', ',', '.', '/', 0,   '*',
    /* 0x38 */ 0,    ' ', 0,   0,   0,   0,   0,   0,
    /* 0x40 */ 0,    0,   0,   0,   0,   0,   0,   0,
    /* 0x48 */ 0,    0,   0,   0,   0,   0,   0,   0,
    /* 0x50 */ 0,    0,   0,   0,   0,   0,   0,   0,
    /* 0x58 */ 0,    0,   0,   0,   0,   0,   0,   0,
    /* 0x60 */ 0,    0,   0,   0,   0,   0,   0,   0,
    /* 0x68 */ 0,    0,   0,   0,   0,   0,   0,   0,
    /* 0x70 */ 0,    0,   0,   0,   0,   0,   0,   0,
    /* 0x78 */ 0,    0,   0,   0,   0,   0,   0,   0,
};

static void keyboard_callback(registers_t *regs) {
    (void)regs;

    uint8_t scancode = inb(0x60);

    if (scancode & 0x80) {
        return; /* key release — nothing to do until we track modifier state */
    }

    char c = scancode_ascii[scancode];
    if (c) {
        terminal_putchar(c);
    }
}

void keyboard_install(void) {
    register_interrupt_handler(32 + 1, keyboard_callback); /* IRQ1 = keyboard */
}
