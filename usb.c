#include "usb.h"

// QEMU raspi4b xHCI USB Host Controller (VL805 over PCIe)
#define PCIE_BASE 0xFD500000UL
#define XHCI_BASE 0x600000000UL

// Memory barrier helpers
static inline void dsb(void) { asm volatile("dsb sy" ::: "memory"); }

static void delay_us(unsigned int us)
{
    unsigned long freq, start, now;
    asm volatile("mrs %0, cntfrq_el0" : "=r"(freq));
    asm volatile("mrs %0, cntpct_el0" : "=r"(start));
    unsigned long ticks = (freq / 1000000) * (unsigned long)us;
    do
    {
        asm volatile("mrs %0, cntpct_el0" : "=r"(now));
    } while ((now - start) < ticks);
}

// USB HID Scancode -> ASCII lookup table (US QWERTY)
static const char hid_normal[128] = {
    0, 0, 0, 0, 'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l',
    'm', 'n', 'o', 'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'y', 'z',
    '1', '2', '3', '4', '5', '6', '7', '8', '9', '0',
    '\n', 27, '\b', '\t', ' ', '-', '=', '[', ']', '\\', '#', ';', '\'', '`', ',', '.', '/'};

static const char hid_shift[128] = {
    0, 0, 0, 0, 'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L',
    'M', 'N', 'O', 'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z',
    '!', '@', '#', '$', '%', '^', '&', '*', '(', ')',
    '\n', 27, '\b', '\t', ' ', '_', '+', '{', '}', '|', '~', ':', '"', '~', '<', '>', '?'};

// xHCI Data Structures (64-byte aligned in RAM)
typedef struct
{
    unsigned long addr;
    unsigned int status;
    unsigned int ctrl;
} __attribute__((packed)) xhci_trb_t;

static unsigned long dcbaa[16] __attribute__((aligned(64)));
static xhci_trb_t cmd_ring[32] __attribute__((aligned(64)));
static xhci_trb_t evt_ring[32] __attribute__((aligned(64)));
static xhci_trb_t ep0_ring[32] __attribute__((aligned(64)));
static xhci_trb_t ep1_ring[32] __attribute__((aligned(64)));

typedef struct
{
    unsigned long base;
    unsigned int size;
    unsigned int rsvd;
} __attribute__((packed)) xhci_erst_t;

static xhci_erst_t erst[1] __attribute__((aligned(64)));
static unsigned int input_ctx[33 * 8] __attribute__((aligned(64)));
static unsigned int dev_ctx[32 * 8] __attribute__((aligned(64)));
static unsigned char hid_buf[8] __attribute__((aligned(64)));
static unsigned char desc_buf[64] __attribute__((aligned(64)));

static int cmd_idx = 0, cmd_cycle = 1;
static int evt_idx = 0, evt_cycle = 1;
static int ep0_idx = 0, ep0_cycle = 1;
static int ep1_idx = 0, ep1_cycle = 1;
static int kbd_slot = 0;
static int kbd_ready = 0;

static volatile unsigned int *op_base;
static volatile unsigned int *rt_base;
static volatile unsigned int *db_base;

static void pcie_init(void)
{
    // Enable PCIe outbound window to 0x600000000 for QEMU raspi4b VL805 xHCI
    volatile unsigned int *pcie = (volatile unsigned int *)PCIE_BASE;
    pcie[0x400C / 4] = 0x00000000;
    pcie[0x4010 / 4] = 0x00000006;
    pcie[0x4070 / 4] = 0x00000000;
    pcie[0x4074 / 4] = 0x00000006;
    pcie[0x4078 / 4] = 0x000FFFFF;
    pcie[0x407C / 4] = 0x00000006;

    // Configure PCIe Bus 1, Device 0, Function 0 (xHCI) BAR0 & Bus Master
    pcie[0x9000 / 4] = (1 << 20);
    volatile unsigned int *cfg = (volatile unsigned int *)(PCIE_BASE + 0x8000);
    cfg[0x10 / 4] = 0x00000004;
    cfg[0x14 / 4] = 0x00000006;
    cfg[0x04 / 4] = 0x00100006; // Memory Space + Bus Master Enable
    dsb();
}

static xhci_trb_t wait_event(void)
{
    for (int timeout = 0; timeout < 200000; timeout++)
    {
        xhci_trb_t trb = evt_ring[evt_idx];
        if ((trb.ctrl & 1) == (unsigned int)evt_cycle)
        {
            evt_idx++;
            if (evt_idx == 32)
            {
                evt_idx = 0;
                evt_cycle ^= 1;
            }
            unsigned long erdp = (unsigned long)&evt_ring[evt_idx] | (1 << 3);
            rt_base[0x38 / 4] = (unsigned int)erdp;
            rt_base[0x3C / 4] = (unsigned int)(erdp >> 32);
            return trb;
        }
        delay_us(5);
    }
    xhci_trb_t empty = {0, 0, 0};
    return empty;
}

static void send_cmd(unsigned long addr, unsigned int status, unsigned int ctrl)
{
    cmd_ring[cmd_idx].addr = addr;
    cmd_ring[cmd_idx].status = status;
    cmd_ring[cmd_idx].ctrl = (ctrl & ~1U) | (unsigned int)cmd_cycle;
    cmd_idx++;
    if (cmd_idx == 31)
    {
        cmd_ring[31].addr = (unsigned long)cmd_ring;
        cmd_ring[31].status = 0;
        cmd_ring[31].ctrl = (6 << 10) | (1 << 1) | (unsigned int)cmd_cycle;
        cmd_idx = 0;
        cmd_cycle ^= 1;
    }
    dsb();
    db_base[0] = 0;
}

static void ep0_control(unsigned char bmReq, unsigned char bReq, unsigned short wVal, unsigned short wIdx, unsigned short wLen, void *data)
{
    unsigned long setup = (unsigned long)bmReq | ((unsigned long)bReq << 8) | ((unsigned long)wVal << 16) | ((unsigned long)wIdx << 32) | ((unsigned long)wLen << 48);

    // Setup TRB
    ep0_ring[ep0_idx].addr = setup;
    ep0_ring[ep0_idx].status = 8;
    ep0_ring[ep0_idx].ctrl = (2 << 10) | (1 << 6) | (wLen > 0 ? (3 << 16) : 0) | (unsigned int)ep0_cycle;
    ep0_idx++;

    // Data TRB (if wLen > 0)
    if (wLen > 0)
    {
        ep0_ring[ep0_idx].addr = (unsigned long)data;
        ep0_ring[ep0_idx].status = wLen;
        ep0_ring[ep0_idx].ctrl = (3 << 10) | (1 << 16) | (unsigned int)ep0_cycle;
        ep0_idx++;
    }

    // Status TRB
    ep0_ring[ep0_idx].addr = 0;
    ep0_ring[ep0_idx].status = 0;
    ep0_ring[ep0_idx].ctrl = (4 << 10) | (1 << 5) | (wLen == 0 ? (1 << 16) : 0) | (unsigned int)ep0_cycle;
    ep0_idx++;

    if (ep0_idx >= 28)
    {
        ep0_ring[ep0_idx].addr = (unsigned long)ep0_ring;
        ep0_ring[ep0_idx].status = 0;
        ep0_ring[ep0_idx].ctrl = (6 << 10) | (1 << 1) | (unsigned int)ep0_cycle;
        ep0_idx = 0;
        ep0_cycle ^= 1;
    }
    dsb();
    db_base[kbd_slot] = 1; // Endpoint 0 DCI = 1
    wait_event();
}

static void queue_kbd_poll(void)
{
    ep1_ring[ep1_idx].addr = (unsigned long)hid_buf;
    ep1_ring[ep1_idx].status = 8;
    ep1_ring[ep1_idx].ctrl = (1 << 10) | (1 << 5) | (unsigned int)ep1_cycle;
    ep1_idx++;
    if (ep1_idx == 31)
    {
        ep1_ring[31].addr = (unsigned long)ep1_ring;
        ep1_ring[31].status = 0;
        ep1_ring[31].ctrl = (6 << 10) | (1 << 1) | (unsigned int)ep1_cycle;
        ep1_idx = 0;
        ep1_cycle ^= 1;
    }
    dsb();
    db_base[kbd_slot] = 3; // Interrupt IN Endpoint 1 DCI = 3
}

void usb_init(void)
{
    pcie_init();

    volatile unsigned int *cap = (volatile unsigned int *)XHCI_BASE;
    unsigned int cap_len = cap[0] & 0xFF;
    op_base = (volatile unsigned int *)(XHCI_BASE + cap_len);
    rt_base = (volatile unsigned int *)(XHCI_BASE + (cap[0x18 / 4] & ~0x1FU));
    db_base = (volatile unsigned int *)(XHCI_BASE + (cap[0x14 / 4] & ~0x3U));

    // Reset xHCI Controller
    op_base[0] &= ~1U;
    while (!(op_base[1] & 1))
        delay_us(100);
    op_base[0] |= 2U;
    while (op_base[0] & 2U)
        delay_us(100);
    while (op_base[1] & (1 << 11))
        delay_us(100);

    op_base[0x38 / 4] = 16; // MaxSlotsEn = 16
    op_base[0x30 / 4] = (unsigned int)(unsigned long)dcbaa;
    op_base[0x34 / 4] = (unsigned int)((unsigned long)dcbaa >> 32);

    op_base[0x18 / 4] = (unsigned int)(unsigned long)cmd_ring | 1;
    op_base[0x1C / 4] = (unsigned int)((unsigned long)cmd_ring >> 32);

    erst[0].base = (unsigned long)evt_ring;
    erst[0].size = 32;
    rt_base[0x28 / 4] = 1;
    rt_base[0x38 / 4] = (unsigned int)(unsigned long)evt_ring;
    rt_base[0x3C / 4] = (unsigned int)((unsigned long)evt_ring >> 32);
    rt_base[0x30 / 4] = (unsigned int)(unsigned long)erst;
    rt_base[0x34 / 4] = (unsigned int)((unsigned long)erst >> 32);

    op_base[0] |= 1U; // Run xHCI
    delay_us(50000);

    // Find connected USB port (QEMU attaches usb-kbd to Port 1 or 2)
    int port = 0;
    for (int p = 1; p <= 4; p++)
    {
        volatile unsigned int *portsc = &op_base[(0x400 + (p - 1) * 0x10) / 4];
        if (*portsc & 1)
        {
            *portsc = (*portsc & 0x0E00C3E0) | (1 << 4); // Port Reset
            delay_us(50000);
            port = p;
            break;
        }
    }
    if (!port)
        return;

    // Enable Slot
    send_cmd(0, 0, (9 << 10));
    xhci_trb_t ev = wait_event();
    kbd_slot = (ev.ctrl >> 24) & 0xFF;
    if (!kbd_slot)
        return;

    dcbaa[kbd_slot] = (unsigned long)dev_ctx;

    // Address Device
    input_ctx[0] = 0;
    input_ctx[1] = 3;                         // Add Context Flags: Slot + EP0
    input_ctx[8 + 0] = (1 << 27) | (1 << 20); // Context Entries = 1, Speed = FS
    input_ctx[8 + 1] = (port << 16);
    input_ctx[16 + 1] = (4 << 3) | (8 << 16); // Control EP, MaxPacket = 8
    input_ctx[16 + 2] = (unsigned int)(unsigned long)ep0_ring | 1;
    input_ctx[16 + 3] = (unsigned int)((unsigned long)ep0_ring >> 32);

    send_cmd((unsigned long)input_ctx, 0, (11 << 10) | ((unsigned int)kbd_slot << 24));
    wait_event();

    // Get Device Descriptor & Set Configuration = 1
    ep0_control(0x80, 6, 0x0100, 0, 8, desc_buf);
    ep0_control(0x00, 9, 1, 0, 0, 0);

    // Configure Interrupt IN Endpoint 1 (DCI = 3) for Keyboard Reports
    input_ctx[0] = 0;
    input_ctx[1] = (1 << 0) | (1 << 3); // Slot + EP1 IN
    input_ctx[8 + 0] = (3 << 27) | (1 << 20);
    input_ctx[32 + 0] = (6 << 16);            // Interval
    input_ctx[32 + 1] = (7 << 3) | (8 << 16); // Interrupt IN, MaxPacket = 8
    input_ctx[32 + 2] = (unsigned int)(unsigned long)ep1_ring | 1;
    input_ctx[32 + 3] = (unsigned int)((unsigned long)ep1_ring >> 32);
    input_ctx[32 + 4] = 8;

    send_cmd((unsigned long)input_ctx, 0, (12 << 10) | ((unsigned int)kbd_slot << 24));
    wait_event();

    kbd_ready = 1;
    queue_kbd_poll();
}

char usb_read_char(void)
{
    if (!kbd_ready)
        return 0;

    static unsigned char last_key = 0;
    while (1)
    {
        xhci_trb_t trb = evt_ring[evt_idx];
        if ((trb.ctrl & 1) == (unsigned int)evt_cycle)
        {
            evt_idx++;
            if (evt_idx == 32)
            {
                evt_idx = 0;
                evt_cycle ^= 1;
            }
            unsigned long erdp = (unsigned long)&evt_ring[evt_idx] | (1 << 3);
            rt_base[0x38 / 4] = (unsigned int)erdp;
            rt_base[0x3C / 4] = (unsigned int)(erdp >> 32);
            unsigned char mod = hid_buf[0];
            unsigned char key = hid_buf[2];
            queue_kbd_poll();
            if (key != 0 && key != last_key && key < 128)
            {
                last_key = key;
                int shift = (mod & 0x22) != 0;
                char c = shift ? hid_shift[key] : hid_normal[key];
                if (c != 0)
                    return c;
            }
            else if (key == 0)
            {
                last_key = 0;
            }
        }
        delay_us(500);
    }
}