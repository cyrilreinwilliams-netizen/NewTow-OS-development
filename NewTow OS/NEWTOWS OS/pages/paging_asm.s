; paging_asm.s — loads the page directory into CR3 and flips on paging via CR0

global paging_enable
paging_enable:
    mov eax, [esp+4]   ; physical address of the page directory
    mov cr3, eax

    mov eax, cr0
    or eax, 0x80000000 ; PG bit
    mov cr0, eax
    ret
