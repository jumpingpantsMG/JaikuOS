#include "net.h"

#define VIRTIO_MMIO_BASE 0x0A000000UL
#define VIRTIO_STRIDE    0x200UL

typedef struct {
    unsigned long addr;
    unsigned int len;
    unsigned short flags;
    unsigned short next;
} __attribute__((packed)) vring_desc_t;

typedef struct {
    unsigned short flags;
    unsigned short idx;
    unsigned short ring[16];
} __attribute__((packed)) vring_avail_t;

typedef struct {
    unsigned int id;
    unsigned int len;
} __attribute__((packed)) vring_used_elem_t;

typedef struct {
    unsigned short flags;
    unsigned short idx;
    vring_used_elem_t ring[16];
} __attribute__((packed)) vring_used_t;

// VirtIO-Net v1 header (10 bytes)
typedef struct {
    unsigned char flags;
    unsigned char gso_type;
    unsigned short hdr_len;
    unsigned short gso_size;
    unsigned short csum_start;
    unsigned short csum_offset;
} __attribute__((packed)) virtio_net_hdr_t;

typedef struct {
    unsigned char raw[8192];
} __attribute__((aligned(4096))) net_vring_t;

static net_vring_t rx_ring_mem;
static net_vring_t tx_ring_mem;
static unsigned char rx_bufs[16][1600] __attribute__((aligned(64)));
static unsigned char tx_buf[1600] __attribute__((aligned(64)));

static volatile unsigned int *net_mmio = 0;
static unsigned short rx_last_used = 0;
static unsigned short tx_last_used = 0;
static int hw_ready = 0;
static int user_connected = 0;

static unsigned char my_mac[6] = {0x52, 0x54, 0x00, 0x12, 0x34, 0x56};
static unsigned char gw_mac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
static int gw_mac_known = 0;

static const unsigned char my_ip[4] = {10, 0, 2, 15};
static const unsigned char gw_ip[4] = {10, 0, 2, 2};

static unsigned long get_ticks(void) {
    unsigned long t;
    asm volatile("mrs %0, cntpct_el0" : "=r"(t));
    return t;
}

static unsigned long get_freq(void) {
    unsigned long f;
    asm volatile("mrs %0, cntfrq_el0" : "=r"(f));
    return f;
}


static unsigned short checksum(const void *data, int len) {
    const unsigned short *p = (const unsigned short *)data;
    unsigned int sum = 0;
    while (len > 1) {
        sum += *p++;
        len -= 2;
    }
    if (len == 1) sum += *(const unsigned char *)p;
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return (unsigned short)(~sum);
}

static void setup_queue(int qsel, net_vring_t *mem) {
    net_mmio[0x30 / 4] = (unsigned int)qsel;
    net_mmio[0x38 / 4] = 16;
    net_mmio[0x3C / 4] = 4096;
    for (int i = 0; i < 8192; i++) mem->raw[i] = 0;

    vring_avail_t *avail = (vring_avail_t *)(mem->raw + 0x0100);
    avail->flags = 1; // No IRQ
    asm volatile("dsb sy" ::: "memory");
    net_mmio[0x40 / 4] = (unsigned int)((unsigned long)mem->raw >> 12);
}

void net_init(void) {
    for (int i = 0; i < 32; i++) {
        volatile unsigned int *mmio = (volatile unsigned int *)(VIRTIO_MMIO_BASE + (unsigned long)i * VIRTIO_STRIDE);
        // Magic == "virt" and DeviceID == 1 (virtio-net)
        if (mmio[0x00 / 4] == 0x74726976 && mmio[0x08 / 4] == 1) {
            net_mmio = mmio;
            break;
        }
    }
    if (!net_mmio) return;

    net_mmio[0x70 / 4] = 0;
    asm volatile("dsb sy" ::: "memory");
    net_mmio[0x70 / 4] = 1 | 2;
    asm volatile("dsb sy" ::: "memory");

    // Read MAC from device config space (0x100) if present
    unsigned int feats = net_mmio[0x10 / 4];
    if (feats & (1 << 5)) { // VIRTIO_NET_F_MAC
        volatile unsigned char *cfg = (volatile unsigned char *)((unsigned long)net_mmio + 0x100);
        for (int m = 0; m < 6; m++) my_mac[m] = cfg[m];
    }
    net_mmio[0x20 / 4] = feats & (1 << 5);
    net_mmio[0x28 / 4] = 4096;

    setup_queue(0, &rx_ring_mem); // Queue 0 = RX
    setup_queue(1, &tx_ring_mem); // Queue 1 = TX

    vring_desc_t  *rx_desc  = (vring_desc_t *)(rx_ring_mem.raw + 0x0000);
    vring_avail_t *rx_avail = (vring_avail_t *)(rx_ring_mem.raw + 0x0100);
    for (int i = 0; i < 16; i++) {
        rx_desc[i].addr  = (unsigned long)rx_bufs[i];
        rx_desc[i].len   = 1520;
        rx_desc[i].flags = 2; // WRITE
        rx_avail->ring[i] = (unsigned short)i;
    }
    rx_avail->idx = 16;
    rx_last_used = 0;
    tx_last_used = 0;

    asm volatile("dsb sy" ::: "memory");
    net_mmio[0x70 / 4] = 1 | 2 | 4; // DRIVER_OK
    asm volatile("dsb sy" ::: "memory");
    net_mmio[0x50 / 4] = 0; // Kick RX queue
    hw_ready = 1;
}

int net_is_ready(void) { return hw_ready; }
void net_set_connected(int en) { user_connected = en; }
int net_is_connected(void) { return hw_ready && user_connected; }

static void send_frame(const unsigned char *frame, int frame_len) {
    if (!hw_ready) return;
    for (int i = 0; i < (int)sizeof(virtio_net_hdr_t); i++) tx_buf[i] = 0;
    for (int i = 0; i < frame_len; i++) tx_buf[sizeof(virtio_net_hdr_t) + i] = frame[i];

    vring_desc_t  *desc  = (vring_desc_t *)(tx_ring_mem.raw + 0x0000);
    vring_avail_t *avail = (vring_avail_t *)(tx_ring_mem.raw + 0x0100);

    unsigned short slot = avail->idx % 16;
    desc[slot].addr  = (unsigned long)tx_buf;
    desc[slot].len   = (unsigned int)(sizeof(virtio_net_hdr_t) + frame_len);
    desc[slot].flags = 0;
    desc[slot].next  = 0;

    avail->ring[slot] = slot;
    asm volatile("dsb sy" ::: "memory");
    avail->idx++;
    asm volatile("dsb sy" ::: "memory");
    net_mmio[0x50 / 4] = 1; // Kick TX queue
}

static int poll_rx_frame(unsigned char **out_frame, int *out_len) {
    if (!hw_ready) return 0;
    unsigned int isr = net_mmio[0x60 / 4];
    if (isr) net_mmio[0x64 / 4] = isr;

    vring_avail_t *rx_avail = (vring_avail_t *)(rx_ring_mem.raw + 0x0100);
    vring_used_t  *rx_used  = (vring_used_t *)(rx_ring_mem.raw + 0x1000);

    asm volatile("dsb sy" ::: "memory");
    if (rx_last_used != rx_used->idx) {
        unsigned int id = rx_used->ring[rx_last_used % 16].id & 0xF;
        unsigned int len = rx_used->ring[rx_last_used % 16].len;
        rx_last_used++;

        rx_avail->ring[rx_avail->idx % 16] = (unsigned short)id;
        asm volatile("dsb sy" ::: "memory");
        rx_avail->idx++;
        net_mmio[0x50 / 4] = 0;

        if (len > sizeof(virtio_net_hdr_t)) {
            *out_frame = rx_bufs[id] + sizeof(virtio_net_hdr_t);
            *out_len = (int)(len - sizeof(virtio_net_hdr_t));
            return 1;
        }
    }
    return 0;
}

static int resolve_gateway_arp(void) {
    if (gw_mac_known) return 1;
    unsigned char pkt[42];
    for (int i = 0; i < 6; i++) pkt[i] = 0xFF;        // Dst: Broadcast
    for (int i = 0; i < 6; i++) pkt[6 + i] = my_mac[i]; // Src: My MAC
    pkt[12] = 0x08; pkt[13] = 0x06; // EtherType: ARP

    pkt[14] = 0x00; pkt[15] = 0x01; // Hardware: Ethernet
    pkt[16] = 0x08; pkt[17] = 0x00; // Protocol: IPv4
    pkt[18] = 6; pkt[19] = 4;
    pkt[20] = 0x00; pkt[21] = 0x01; // Opcode: Request
    for (int i = 0; i < 6; i++) pkt[22 + i] = my_mac[i];
    for (int i = 0; i < 4; i++) pkt[28 + i] = my_ip[i];
    for (int i = 0; i < 6; i++) pkt[32 + i] = 0x00;
    for (int i = 0; i < 4; i++) pkt[38 + i] = gw_ip[i];

    send_frame(pkt, 42);

    unsigned long freq = get_freq();
    unsigned long start = get_ticks();
    while (((get_ticks() - start) * 1000UL) / freq < 400) {
        unsigned char *rx;
        int rlen;
        if (poll_rx_frame(&rx, &rlen) && rlen >= 42) {
            if (rx[12] == 0x08 && rx[13] == 0x06 && rx[20] == 0x00 && rx[21] == 0x02) {
                for (int i = 0; i < 6; i++) gw_mac[i] = rx[22 + i];
                gw_mac_known = 1;
                return 1;
            }
        }
    }
    return 0;
}

int net_ping_gateway(void) {
    if (!net_is_connected()) return -1;
    if (!resolve_gateway_arp()) return -1;

    unsigned char pkt[42];
    for (int i = 0; i < 6; i++) pkt[i] = gw_mac[i];
    for (int i = 0; i < 6; i++) pkt[6 + i] = my_mac[i];
    pkt[12] = 0x08; pkt[13] = 0x00; // IPv4

    // IPv4 Header (20 bytes at offset 14)
    pkt[14] = 0x45; pkt[15] = 0x00;
    pkt[16] = 0x00; pkt[17] = 28; // Total len = 28
    pkt[18] = 0x12; pkt[19] = 0x34;
    pkt[20] = 0x00; pkt[21] = 0x00;
    pkt[22] = 64;   pkt[23] = 1;    // TTL=64, Proto=ICMP(1)
    pkt[24] = 0x00; pkt[25] = 0x00;
    for (int i = 0; i < 4; i++) pkt[26 + i] = my_ip[i];
    for (int i = 0; i < 4; i++) pkt[30 + i] = gw_ip[i];
    unsigned short ip_csum = checksum(&pkt[14], 20);
    pkt[24] = ip_csum & 0xFF;
    pkt[25] = (ip_csum >> 8) & 0xFF;

    // ICMP Echo Request (8 bytes at offset 34)
    pkt[34] = 8; pkt[35] = 0; // Type 8 = Echo Request
    pkt[36] = 0; pkt[37] = 0;
    pkt[38] = 0x00; pkt[39] = 0x01;
    pkt[40] = 0x00; pkt[41] = 0x01;
    unsigned short icmp_csum = checksum(&pkt[34], 8);
    pkt[36] = icmp_csum & 0xFF;
    pkt[37] = (icmp_csum >> 8) & 0xFF;

    unsigned long freq = get_freq();
    unsigned long start = get_ticks();
    send_frame(pkt, 42);

    while (((get_ticks() - start) * 1000UL) / freq < 800) {
        unsigned char *rx;
        int rlen;
        if (poll_rx_frame(&rx, &rlen) && rlen >= 42) {
            if (rx[12] == 0x08 && rx[13] == 0x00 && rx[23] == 1 && rx[34] == 0) {
                int ms = (int)(((get_ticks() - start) * 1000UL) / freq);
                return (ms < 1) ? 1 : ms;
            }
        }
    }
    return -1;
}
