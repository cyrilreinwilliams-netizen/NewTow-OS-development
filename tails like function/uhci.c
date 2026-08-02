#include "uhci.h"
#include "io.h"

#define UHCI_REG_USBCMD    0x00
#define UHCI_REG_USBSTS    0x02
#define UHCI_REG_FRNUM     0x06
#define UHCI_REG_FLBASEADD 0x08
#define UHCI_REG_SOFMOD    0x0C
#define UHCI_REG_PORTSC1   0x10
#define UHCI_REG_PORTSC2   0x12

#define USBCMD_RS     0x0001u
#define USBCMD_GRESET 0x0004u
#define USBCMD_CF     0x0040u

#define PORTSC_CCS   0x0001u
#define PORTSC_CSC   0x0002u
#define PORTSC_PE    0x0004u
#define PORTSC_PEC   0x0008u
#define PORTSC_LS    0x0100u /* low speed device attached */
#define PORTSC_RESET 0x0200u

static uint16_t g_io_base;

static uint16_t port_reg(int port) {
    return (uint16_t)(port == 0 ? UHCI_REG_PORTSC1 : UHCI_REG_PORTSC2);
}

/* No PIT/timer set up yet at this stage, so delays are approximated with a
 * calibration-free busy loop over an I/O write to the unused diagnostic
 * port (io_wait/port 0x80) -- generous iteration counts rather than precise
 * timing, since overshooting a USB reset window is harmless but
 * undershooting it isn't. Revisit once a PIT-based sleep() exists. */
static void delay_loop(uint32_t iterations) {
    for (volatile uint32_t i = 0; i < iterations; i++) {
        io_wait();
    }
}

/* --- TD/QH pool -----------------------------------------------------------
 * Statically allocated so the 16-byte (TD/QH) and 4096-byte (frame list)
 * alignment UHCI requires is guaranteed without needing an aligned heap
 * allocator. Only one control transfer happens at a time here (synchronous
 * driver, no concurrent transfers), so a small fixed pool is all this needs.
 */

typedef struct uhci_td {
    volatile uint32_t link;
    volatile uint32_t cs;
    volatile uint32_t token;
    volatile uint32_t buffer;
} __attribute__((aligned(16))) uhci_td_t;

typedef struct uhci_qh {
    volatile uint32_t head_link;
    volatile uint32_t element_link;
} __attribute__((aligned(16))) uhci_qh_t;

#define UHCI_PTR_TERMINATE 0x1u
#define UHCI_PTR_QH        0x2u
#define UHCI_PTR_DEPTH     0x4u

#define TD_CS_ACTIVE      (1u << 23)
#define TD_CS_STALLED     (1u << 22)
#define TD_CS_DBUF_ERR    (1u << 21)
#define TD_CS_BABBLE      (1u << 20)
#define TD_CS_CRC_TIMEOUT (1u << 18)
#define TD_CS_BITSTUFF    (1u << 17)
#define TD_CS_ERROR_MASK  (TD_CS_STALLED | TD_CS_DBUF_ERR | TD_CS_BABBLE | TD_CS_CRC_TIMEOUT | TD_CS_BITSTUFF)
#define TD_CS_LS          (1u << 26)
#define TD_CS_ERR3        (3u << 27) /* max retry count before giving up */
#define TD_CS_SPD         (1u << 29) /* short packet detect */

#define PID_SETUP 0x2Du
#define PID_IN    0x69u
#define PID_OUT   0xE1u

#define UHCI_MAX_TDS 8

static uint32_t frame_list[1024] __attribute__((aligned(4096)));
static uhci_qh_t control_qh __attribute__((aligned(16)));
static uhci_td_t tds[UHCI_MAX_TDS] __attribute__((aligned(16)));

/* Scratch buffers TDs point their buffer field at. Identity-mapped, so the
 * address is directly usable as the "physical" address UHCI DMAs to/from. */
static uint8_t setup_pkt[8] __attribute__((aligned(16)));
static uint8_t data_buf[64] __attribute__((aligned(16)));

static uint32_t td_token(uint8_t pid, uint8_t addr, uint8_t endp, uint8_t toggle, uint32_t len) {
    uint32_t len_field = (len == 0) ? 0x7FFu : ((len - 1) & 0x7FFu);
    return (uint32_t)pid
         | ((uint32_t)(addr & 0x7F) << 8)
         | ((uint32_t)(endp & 0x0F) << 15)
         | ((uint32_t)(toggle & 1) << 19)
         | (len_field << 21);
}

void uhci_init(uint16_t io_base) {
    g_io_base = io_base;

    /* Global reset, then clear it -- brings the controller to a known
     * state regardless of what firmware/BIOS left it in. */
    outw(io_base + UHCI_REG_USBCMD, USBCMD_GRESET);
    delay_loop(50000);
    outw(io_base + UHCI_REG_USBCMD, 0);
    delay_loop(10000);

    /* Every frame list slot points at the same control queue head -- no
     * bandwidth reservation/multiple queues yet, just one synchronous
     * control-transfer queue serviced every frame. */
    for (int i = 0; i < 1024; i++) {
        frame_list[i] = ((uint32_t)&control_qh) | UHCI_PTR_QH;
    }

    control_qh.head_link = UHCI_PTR_TERMINATE;
    control_qh.element_link = UHCI_PTR_TERMINATE;

    outl(io_base + UHCI_REG_FLBASEADD, (uint32_t)&frame_list[0]);
    outw(io_base + UHCI_REG_FRNUM, 0);
    outb(io_base + UHCI_REG_SOFMOD, 0x40);

    outw(io_base + UHCI_REG_USBSTS, 0xFFFF); /* clear any pending status bits */
    outw(io_base + UHCI_REG_USBCMD, USBCMD_RS | USBCMD_CF);
}

int uhci_port_connected(int port) {
    uint16_t status = inw((uint16_t)(g_io_base + port_reg(port)));
    return (status & PORTSC_CCS) ? 1 : 0;
}

int uhci_reset_port(int port) {
    uint16_t reg = (uint16_t)(g_io_base + port_reg(port));

    outw(reg, PORTSC_RESET);
    delay_loop(60000); /* USB spec requires >=50ms reset assertion */
    outw(reg, 0);
    delay_loop(2000);

    uint16_t status = inw(reg);
    if (!(status & PORTSC_CCS)) {
        return 0; /* nothing actually connected */
    }

    outw(reg, (uint16_t)(status | PORTSC_CSC | PORTSC_PEC)); /* ack change bits, write-1-to-clear */
    delay_loop(1000);
    outw(reg, PORTSC_PE);
    delay_loop(5000);

    status = inw(reg);
    return (status & PORTSC_PE) ? 1 : 0;
}

/* Links [chain[0]..chain[count-1]] depth-first, submits to the control QH,
 * polls the last TD for completion, then double-checks every TD in the
 * chain actually ran with no errors (an earlier TD erroring halts the
 * queue before later ones ever get processed). */
static int run_td_chain(uhci_td_t **chain, int count) {
    for (int i = 0; i < count; i++) {
        chain[i]->link = (i == count - 1)
            ? UHCI_PTR_TERMINATE
            : (((uint32_t)chain[i + 1]) | UHCI_PTR_DEPTH);
    }

    control_qh.element_link = (uint32_t)chain[0];

    uhci_td_t *last = chain[count - 1];
    int finished = 0;
    for (uint32_t spins = 0; spins < 500000; spins++) {
        if (!(last->cs & TD_CS_ACTIVE)) {
            finished = 1;
            break;
        }
    }

    int success = finished && !(last->cs & TD_CS_ERROR_MASK);
    if (success) {
        for (int i = 0; i < count; i++) {
            if ((chain[i]->cs & TD_CS_ERROR_MASK) || (chain[i]->cs & TD_CS_ACTIVE)) {
                success = 0;
                break;
            }
        }
    }

    control_qh.element_link = UHCI_PTR_TERMINATE; /* stop the queue */
    return success;
}

int uhci_get_device_descriptor(int port, usb_device_descriptor_t *out) {
    uint16_t port_status = inw((uint16_t)(g_io_base + port_reg(port)));
    uint32_t ls_flag = (port_status & PORTSC_LS) ? TD_CS_LS : 0;

    /* Standard GET_DESCRIPTOR(DEVICE) request, wLength=18 (full device
     * descriptor size). Talks to device address 0 (default) -- no
     * SET_ADDRESS step, since this driver only ever identifies one device
     * at a time rather than maintaining a persistent addressed session. */
    setup_pkt[0] = 0x80; /* bmRequestType: device-to-host, standard, device */
    setup_pkt[1] = 0x06; /* bRequest: GET_DESCRIPTOR */
    setup_pkt[2] = 0x00; /* wValue low: descriptor index 0 */
    setup_pkt[3] = 0x01; /* wValue high: descriptor type 1 = DEVICE */
    setup_pkt[4] = 0x00; /* wIndex low */
    setup_pkt[5] = 0x00; /* wIndex high */
    setup_pkt[6] = 18;   /* wLength low */
    setup_pkt[7] = 0;    /* wLength high */

    for (int i = 0; i < 64; i++) data_buf[i] = 0;

    uhci_td_t *chain[UHCI_MAX_TDS];
    int n = 0;

    tds[n].cs = TD_CS_ACTIVE | TD_CS_ERR3 | ls_flag;
    tds[n].token = td_token(PID_SETUP, 0, 0, 0, 8);
    tds[n].buffer = (uint32_t)setup_pkt;
    chain[n] = &tds[n];
    n++;

    /* Data stage: read the 18-byte descriptor in <=8-byte chunks -- the
     * guaranteed-safe max packet size for control endpoint 0 before we
     * actually know the device's real bMaxPacketSize0 (which is itself a
     * field in the descriptor we're trying to read). */
    uint32_t remaining = 18;
    uint32_t offset = 0;
    uint8_t toggle = 1; /* first data TD after SETUP is always DATA1 */
    while (remaining > 0 && n < UHCI_MAX_TDS - 1) {
        uint32_t chunk = remaining < 8 ? remaining : 8;
        tds[n].cs = TD_CS_ACTIVE | TD_CS_ERR3 | ls_flag | TD_CS_SPD;
        tds[n].token = td_token(PID_IN, 0, 0, toggle, chunk);
        tds[n].buffer = (uint32_t)(data_buf + offset);
        chain[n] = &tds[n];
        n++;
        toggle = (uint8_t)(toggle ^ 1);
        offset += chunk;
        remaining -= chunk;
    }

    /* Status stage: zero-length OUT, always DATA1 */
    tds[n].cs = TD_CS_ACTIVE | TD_CS_ERR3 | ls_flag;
    tds[n].token = td_token(PID_OUT, 0, 0, 1, 0);
    tds[n].buffer = 0;
    chain[n] = &tds[n];
    n++;

    if (!run_td_chain(chain, n)) {
        return 0;
    }

    usb_device_descriptor_t *desc = (usb_device_descriptor_t *)data_buf;
    *out = *desc;
    return 1;
}
