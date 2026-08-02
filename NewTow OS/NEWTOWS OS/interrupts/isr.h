#ifndef NEWTOWOS_ISR_H
#define NEWTOWOS_ISR_H

#include <stdint.h>

/*
 * Snapshot of registers at the moment an interrupt fired. Field order here
 * must exactly match the order isr_stubs.s pushes them onto the stack —
 * see the comment at the top of that file before changing either one.
 */
typedef struct registers {
    uint32_t ds;
    uint32_t edi, esi, ebp, esp, ebx, edx, ecx, eax;
    uint32_t int_no, err_code;
    uint32_t eip, cs, eflags;
} registers_t;

typedef void (*isr_t)(registers_t *);

void isr_install(void);
void irq_install(void);

/* Register a handler for interrupt number n (use 32+irq_number for hardware IRQs) */
void register_interrupt_handler(uint8_t n, isr_t handler);

#endif
