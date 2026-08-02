; boot.s — Multiboot2 header + entry point for NEWTOWOS
; Assembled as 32-bit; GRUB loads us in 32-bit protected mode per the Multiboot2 spec.

MB2_MAGIC       equ 0xE85250D6      ; multiboot2 magic number GRUB looks for
MB2_ARCH        equ 0               ; 0 = i386 protected mode
MB2_HEADER_LEN  equ (header_end - header_start)
MB2_CHECKSUM    equ -(MB2_MAGIC + MB2_ARCH + MB2_HEADER_LEN)

section .multiboot
align 8
header_start:
    dd MB2_MAGIC
    dd MB2_ARCH
    dd MB2_HEADER_LEN
    dd MB2_CHECKSUM

    ; end tag (required, type=0 size=8)
    align 8
    dw 0    ; type
    dw 0    ; flags
    dd 8    ; size
header_end:

section .bss
align 16
stack_bottom:
    resb 16384              ; 16 KiB kernel stack
stack_top:

section .text
bits 32
global _start
extern kernel_main

_start:
    mov esp, stack_top      ; set up our own stack, GRUB gives us none

    ; ebx = pointer to multiboot2 info struct, eax = magic value (passed by GRUB)
    push ebx
    push eax

    call kernel_main

    ; kernel_main should never return, but if it does, halt forever
    cli
.hang:
    hlt
    jmp .hang
