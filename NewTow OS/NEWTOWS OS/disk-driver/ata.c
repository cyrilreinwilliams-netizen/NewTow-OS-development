#include "ata.h"
#include "io.h"

#define ATA_DATA       0x1F0
#define ATA_SECCOUNT   0x1F2
#define ATA_LBA_LOW    0x1F3
#define ATA_LBA_MID    0x1F4
#define ATA_LBA_HIGH   0x1F5
#define ATA_DRIVE_HEAD 0x1F6
#define ATA_STATUS     0x1F7
#define ATA_COMMAND    0x1F7
#define ATA_CTRL       0x3F6 /* alternate status / device control, primary bus */

#define ATA_SR_BSY 0x80u
#define ATA_SR_DRQ 0x08u

#define ATA_CMD_READ_SECTORS  0x20u
#define ATA_CMD_WRITE_SECTORS 0x30u
#define ATA_CMD_CACHE_FLUSH   0xE7u

/* Reading the alternate status port takes ~100ns and has no side effects on
 * the command block registers -- reading it 4 times gives the ~400ns delay
 * the ATA spec wants after selecting a drive, before trusting STATUS. */
static void ata_delay_400ns(void) {
    for (int i = 0; i < 4; i++) {
        inb(ATA_CTRL);
    }
}

static void ata_wait_bsy_clear(void) {
    while (inb(ATA_STATUS) & ATA_SR_BSY) { }
}

static void ata_wait_drq_set(void) {
    while (!(inb(ATA_STATUS) & ATA_SR_DRQ)) { }
}

static void ata_select_lba(uint32_t lba) {
    /* 0xE0 = LBA mode + master drive; low nibble carries LBA bits 24-27 */
    outb(ATA_DRIVE_HEAD, (uint8_t)(0xE0u | ((lba >> 24) & 0x0Fu)));
    ata_delay_400ns();

    outb(ATA_SECCOUNT, 1);
    outb(ATA_LBA_LOW,  (uint8_t)(lba & 0xFFu));
    outb(ATA_LBA_MID,  (uint8_t)((lba >> 8) & 0xFFu));
    outb(ATA_LBA_HIGH, (uint8_t)((lba >> 16) & 0xFFu));
}

void ata_read_sector(uint32_t lba, uint16_t *buf) {
    ata_wait_bsy_clear();
    ata_select_lba(lba);
    outb(ATA_COMMAND, ATA_CMD_READ_SECTORS);

    ata_wait_bsy_clear();
    ata_wait_drq_set();

    for (int i = 0; i < 256; i++) {
        buf[i] = inw(ATA_DATA);
    }
}

void ata_write_sector(uint32_t lba, const uint16_t *buf) {
    ata_wait_bsy_clear();
    ata_select_lba(lba);
    outb(ATA_COMMAND, ATA_CMD_WRITE_SECTORS);

    ata_wait_bsy_clear();
    ata_wait_drq_set();

    for (int i = 0; i < 256; i++) {
        outw(ATA_DATA, buf[i]);
    }

    /* Force the write out rather than trusting it's landed -- matters for
     * anything that needs to survive past this exact session. */
    outb(ATA_COMMAND, ATA_CMD_CACHE_FLUSH);
    ata_wait_bsy_clear();
}
