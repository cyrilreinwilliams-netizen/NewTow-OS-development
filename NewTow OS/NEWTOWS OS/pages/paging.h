#ifndef NEWTOWOS_PAGING_H
#define NEWTOWOS_PAGING_H

/* Sets up a page directory that identity-maps the first PAGING_IDENTITY_MB
 * of physical memory, installs a page-fault handler, and turns paging on.
 * Must run after pmm_init() (it allocates page tables via the PMM). */
void paging_init(void);

#endif
