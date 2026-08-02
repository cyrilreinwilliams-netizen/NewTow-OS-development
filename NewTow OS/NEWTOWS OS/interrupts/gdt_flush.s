; gdt_flush.s — loads the GDT pointer passed in and reloads all segment
; registers plus CS (via far jump, the only way to reload CS on x86).

global gdt_flush
gdt_flush:
    mov eax, [esp+4]      ; pointer to gdt_ptr struct, passed by the C caller
    lgdt [eax]

    mov ax, 0x10           ; kernel data selector = GDT entry 2 (index 2 * 8 bytes)
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    jmp 0x08:.flush         ; kernel code selector = GDT entry 1 (index 1 * 8 bytes)
.flush:
    ret
