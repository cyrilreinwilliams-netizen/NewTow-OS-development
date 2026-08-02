#ifndef NEWTOWOS_ATA_H
#define NEWTOWOS_ATA_H

#include <stdint.h>

/* Reads/writes one 512-byte sector via the primary ATA bus, master drive,
 * 28-bit LBA, polled PIO mode (no IRQs -- simplest correct thing for a
 * first block driver). buf must point to at least 512 bytes. */
void ata_read_sector(uint32_t lba, uint16_t *buf);
void ata_write_sector(uint32_t lba, const uint16_t *buf);

#endif
