#ifndef NEWTOWOS_UHCI_H
#define NEWTOWOS_UHCI_H

#include <stdint.h>

#define UHCI_MAX_PORTS 2 /* PIIX3 UHCI (what QEMU emulates) has exactly 2 root ports */

typedef struct usb_device_descriptor {
    uint8_t length;
    uint8_t descriptor_type;
    uint16_t usb_version;
    uint8_t device_class;
    uint8_t device_subclass;
    uint8_t device_protocol;
    uint8_t max_packet_size0;
    uint16_t vendor_id;
    uint16_t product_id;
    uint16_t device_version;
    uint8_t manufacturer_idx;
    uint8_t product_idx;
    uint8_t serial_idx;
    uint8_t num_configurations;
} __attribute__((packed)) usb_device_descriptor_t;

/* io_base is BAR4 with the low "I/O space" indicator bit already masked
 * off (i.e. BAR4 & ~0x3). Brings the controller out of reset and starts
 * the frame list running. */
void uhci_init(uint16_t io_base);

/* Returns 1 if a device is currently connected on the given root port
 * (0 or 1), 0 otherwise. Does not indicate the port has been reset/enabled
 * yet -- see uhci_reset_port(). */
int uhci_port_connected(int port);

/* Resets and enables a root port per the UHCI spec's reset sequence.
 * Returns 1 on success (port ended up enabled), 0 otherwise. */
int uhci_reset_port(int port);

/* Performs the two standard control transfers needed to identify a device
 * freshly connected on the given port: SET_ADDRESS (assigns USB address 1
 * -- fine since we only ever talk to one device at a time in this driver)
 * followed by GET_DESCRIPTOR(DEVICE). Fills *out on success.
 * Returns 1 on success, 0 on any transfer failure/timeout. */
int uhci_get_device_descriptor(int port, usb_device_descriptor_t *out);

#endif
