#include "virtio_input.h"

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

typedef struct {
    unsigned short type;
    unsigned short code;
    unsigned int value;
} __attribute__((packed)) virtio_input_event_t;

// Exact VirtIO v1 contiguous ring layout (QueueSize = 16, QueueAlign = 4096):
// Offset 0x0000: desc[16] (16 * 16 = 256 bytes)
// Offset 0x0100: avail    (4 + 16 * 2 = 36 bytes)
// Offset 0x1000: used     (aligned to 4096 bytes)
typedef struct {
    unsigned char raw[8192];
} __attribute__((aligned(4096))) vring_page_t;

static vring_page_t vring_mem[4];
static virtio_input_event_t q_ev[4][16] __attribute__((aligned(64)));

static volatile unsigned int *dev_mmio[4];
static unsigned short dev_last_used[4];
static int dev_active[4];

static int shift_held = 0;
static char char_queue[64];
static int q_head = 0, q_tail = 0;

static int mouse_x = 400;
static int mouse_y = 300;
static int mouse_clicked = 0;
static int scroll_accum = 0;
static unsigned long last_activity_tick = 0;

static const char ev_normal[128] = {
    0, 27, '1','2','3','4','5','6','7','8','9','0','-','=','\b',
    '\t','q','w','e','r','t','y','u','i','o','p','[',']','\n',
    0, 'a','s','d','f','g','h','j','k','l',';','\'','`',
    0, '\\','z','x','c','v','b','n','m',',','.','/', 0, '*', 0, ' '
};

static const char ev_shift[128] = {
    0, 27, '!','@','#','$','%','^','&','*','(',')','_','+','\b',
    '\t','Q','W','E','R','T','Y','U','I','O','P','{','}','\n',
    0, 'A','S','D','F','G','H','J','K','L',':','"','~',
    0, '|','Z','X','C','V','B','N','M','<','>','?', 0, '*', 0, ' '
};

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

void input_reset_idle(void) {
    last_activity_tick = get_ticks();
}

unsigned long input_idle_ms(void) {
    unsigned long now = get_ticks();
    unsigned long freq = get_freq();
    if (freq == 0) return 0;
    return ((now - last_activity_tick) * 1000UL) / freq;
}

static void push_char(char c) {
    if (!c) return;
    int next = (q_head + 1) % 64;
    if (next != q_tail) {
        char_queue[q_head] = c;
        q_head = next;
    }
}

static void init_one_dev(int idx, volatile unsigned int *mmio) {
    dev_mmio[idx] = mmio;

    // 1. Reset & set ACKNOWLEDGE | DRIVER
    mmio[0x70 / 4] = 0;
    asm volatile("dsb sy" ::: "memory");
    mmio[0x70 / 4] = 1 | 2;
    asm volatile("dsb sy" ::: "memory");

    // 2. Accept default v1 features
    mmio[0x20 / 4] = 0;

    // 3. VirtIO v1 requires GuestPageSize BEFORE QueuePFN
    mmio[0x28 / 4] = 4096;

    // 4. Select Queue 0, set QueueNum = 16, QueueAlign = 4096
    mmio[0x30 / 4] = 0;
    if (mmio[0x34 / 4] < 16) return;
    mmio[0x38 / 4] = 16;
    mmio[0x3C / 4] = 4096;

    // Zero the 8KB ring page
    for (int b = 0; b < 8192; b++) vring_mem[idx].raw[b] = 0;

    vring_desc_t  *desc  = (vring_desc_t *)(vring_mem[idx].raw + 0x0000);
    vring_avail_t *avail = (vring_avail_t *)(vring_mem[idx].raw + 0x0100);

    avail->flags = 1; // VRING_AVAIL_F_NO_INTERRUPT
    for (int i = 0; i < 16; i++) {
        desc[i].addr  = (unsigned long)&q_ev[idx][i];
        desc[i].len   = (unsigned int)sizeof(virtio_input_event_t);
        desc[i].flags = 2; // VRING_DESC_F_WRITE
        desc[i].next  = 0;
        avail->ring[i] = (unsigned short)i;
    }
    avail->idx = 16;
    dev_last_used[idx] = 0;
    asm volatile("dsb sy" ::: "memory");

    // 5. Write physical page frame number (address >> 12) to QueuePFN (0x40)
    mmio[0x40 / 4] = (unsigned int)((unsigned long)vring_mem[idx].raw >> 12);

    // 6. Set DRIVER_OK and notify Queue 0
    dev_active[idx] = 1;
    asm volatile("dsb sy" ::: "memory");
    mmio[0x70 / 4] = 1 | 2 | 4;
    asm volatile("dsb sy" ::: "memory");
    mmio[0x50 / 4] = 0;
}

void input_init(void) {
    int found = 0;
    for (int i = 0; i < 32 && found < 4; i++) {
        volatile unsigned int *mmio = (volatile unsigned int *)(VIRTIO_MMIO_BASE + (unsigned long)i * VIRTIO_STRIDE);
        if (mmio[0x00 / 4] == 0x74726976 && mmio[0x08 / 4] == 18) {
            init_one_dev(found, mmio);
            found++;
        }
    }
    input_reset_idle();
}

void input_poll(void) {
    for (int d = 0; d < 4; d++) {
        if (!dev_active[d]) continue;

        unsigned int isr = dev_mmio[d][0x60 / 4];
        if (isr) dev_mmio[d][0x64 / 4] = isr;

        vring_desc_t  *desc  = (vring_desc_t *)(vring_mem[d].raw + 0x0000);
        vring_avail_t *avail = (vring_avail_t *)(vring_mem[d].raw + 0x0100);
        vring_used_t  *used  = (vring_used_t *)(vring_mem[d].raw + 0x1000);

        asm volatile("dsb sy" ::: "memory");
        while (dev_last_used[d] != used->idx) {
            unsigned int id = used->ring[dev_last_used[d] % 16].id & 0xF;
            virtio_input_event_t ev = q_ev[d][id];

            if (ev.type == 1) { // EV_KEY
                input_reset_idle();
                if (ev.code == 42 || ev.code == 54) {
                    shift_held = (ev.value != 0);
                } else if (ev.code == 272) { // BTN_LEFT
                    if (ev.value == 1) mouse_clicked = 1;
                } else if (ev.value == 1 && ev.code < 128) {
                    char c = shift_held ? ev_shift[ev.code] : ev_normal[ev.code];
                    push_char(c);
                }
            } else if (ev.type == 2) { // EV_REL (Trackpad 2-finger scroll wheel)
                input_reset_idle();
                if (ev.code == 8) scroll_accum += (int)ev.value;
            } else if (ev.type == 3) { // EV_ABS (0..32767 -> 800x600)
                input_reset_idle();
                if (ev.code == 0) mouse_x = (int)((ev.value * 800) / 32768);
                if (ev.code == 1) mouse_y = (int)((ev.value * 600) / 32768);
            }

            desc[id].addr  = (unsigned long)&q_ev[d][id];
            desc[id].len   = (unsigned int)sizeof(virtio_input_event_t);
            desc[id].flags = 2;
            desc[id].next  = 0;

            avail->ring[avail->idx % 16] = (unsigned short)id;
            asm volatile("dsb sy" ::: "memory");
            avail->idx++;
            dev_last_used[d]++;
            asm volatile("dsb sy" ::: "memory");
            dev_mmio[d][0x50 / 4] = 0;
        }
    }
}

char input_get_char(void) {
    input_poll();
    if (q_head == q_tail) return 0;
    char c = char_queue[q_tail];
    q_tail = (q_tail + 1) % 64;
    return c;
}

int input_mouse_x(void) { input_poll(); return mouse_x; }
int input_mouse_y(void) { input_poll(); return mouse_y; }
int input_mouse_clicked(void) {
    input_poll();
    int c = mouse_clicked;
    mouse_clicked = 0;
    return c;
}
void input_clear_click(void) { mouse_clicked = 0; }

int input_consume_scroll(void) {
    input_poll();
    int s = scroll_accum;
    scroll_accum = 0;
    return s;
}
