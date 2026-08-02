#include "pci.h"
#include "io.h"

#define PCI_CONFIG_ADDRESS 0xCF8
#define PCI_CONFIG_DATA    0xCFC

static uint32_t pci_address(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    return 0x80000000u
         | ((uint32_t)bus << 16)
         | ((uint32_t)(slot & 0x1F) << 11)
         | ((uint32_t)(func & 0x07) << 8)
         | (offset & 0xFCu);
}

uint32_t pci_config_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    outl(PCI_CONFIG_ADDRESS, pci_address(bus, slot, func, offset));
    return inl(PCI_CONFIG_DATA);
}

uint16_t pci_config_read16(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    uint32_t val = pci_config_read32(bus, slot, func, offset & 0xFC);
    return (uint16_t)((val >> ((offset & 2) * 8)) & 0xFFFF);
}

uint8_t pci_config_read8(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    uint32_t val = pci_config_read32(bus, slot, func, offset & 0xFC);
    return (uint8_t)((val >> ((offset & 3) * 8)) & 0xFF);
}

void pci_config_write16(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset, uint16_t value) {
    uint32_t aligned = pci_config_read32(bus, slot, func, offset & 0xFC);
    uint32_t shift = (offset & 2) * 8;
    aligned = (aligned & ~(0xFFFFu << shift)) | ((uint32_t)value << shift);
    outl(PCI_CONFIG_ADDRESS, pci_address(bus, slot, func, offset));
    outl(PCI_CONFIG_DATA, aligned);
}

int pci_find_device(uint8_t class_code, uint8_t subclass, uint8_t prog_if, pci_device_t *out) {
    for (uint32_t bus = 0; bus < 256; bus++) {
        for (uint32_t slot = 0; slot < 32; slot++) {
            for (uint32_t func = 0; func < 8; func++) {
                uint16_t vendor = pci_config_read16((uint8_t)bus, (uint8_t)slot, (uint8_t)func, 0x00);
                if (vendor == 0xFFFF) {
                    if (func == 0) break; /* no device at all in this slot */
                    continue;             /* this function doesn't exist, but others might */
                }

                uint8_t header_class = pci_config_read8((uint8_t)bus, (uint8_t)slot, (uint8_t)func, 0x0B);
                uint8_t header_subclass = pci_config_read8((uint8_t)bus, (uint8_t)slot, (uint8_t)func, 0x0A);
                uint8_t header_prog_if = pci_config_read8((uint8_t)bus, (uint8_t)slot, (uint8_t)func, 0x09);

                if (header_class == class_code && header_subclass == subclass && header_prog_if == prog_if) {
                    out->bus = (uint8_t)bus;
                    out->slot = (uint8_t)slot;
                    out->func = (uint8_t)func;
                    out->vendor_id = vendor;
                    out->device_id = pci_config_read16((uint8_t)bus, (uint8_t)slot, (uint8_t)func, 0x02);
                    out->class_code = header_class;
                    out->subclass = header_subclass;
                    out->prog_if = header_prog_if;
                    for (int b = 0; b < 6; b++) {
                        out->bar[b] = pci_config_read32((uint8_t)bus, (uint8_t)slot, (uint8_t)func, (uint8_t)(0x10 + b * 4));
                    }
                    return 1;
                }

                /* Only worth checking multifunction beyond func 0 if bit 7
                 * of the header type is set; skip needlessly probing 7
                 * nonexistent functions on every ordinary single-function
                 * device (which is most of them). */
                if (func == 0) {
                    uint8_t header_type = pci_config_read8((uint8_t)bus, (uint8_t)slot, 0, 0x0E);
                    if (!(header_type & 0x80)) break;
                }
            }
        }
    }
    return 0;
}
