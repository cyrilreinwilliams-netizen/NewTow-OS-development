; idt_load.s — loads the IDT pointer passed in from C

global idt_load
idt_load:
    mov eax, [esp+4]
    lidt [eax]
    ret
