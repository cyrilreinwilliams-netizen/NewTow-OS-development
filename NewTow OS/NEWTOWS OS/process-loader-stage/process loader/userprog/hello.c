#include "../kernel/pes_abi.h"

/*
 * NEWTOWOS's first loaded executable. Freestanding, no libc, no linkage
 * against the kernel at all -- the only way this talks back to the world
 * is through the pes_syscalls_t table the loader hands it.
 *
 * Placed in its own ".text.entry" section so the linker script
 * (src/userprog/linker.ld) can force it to the very start of the code
 * blob -- see that file for why entry_offset ends up being computed
 * rather than hardcoded, even though it's 0 in practice.
 */
__attribute__((section(".text.entry")))
void pes_main(const pes_syscalls_t *sys) {
    sys->write("Hello from a .pes program!\n");
    sys->write("This is NEWTOWOS's first loaded executable, running out of\n");
    sys->write("its own reserved memory region and talking back to the\n");
    sys->write("kernel through a syscall table -- no static linking involved.\n");
    sys->write("2 + 2 = ");
    sys->write_dec(2 + 2);
    sys->putchar('\n');
}
