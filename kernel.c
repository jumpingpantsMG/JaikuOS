#include "fb.h"
#include "virtio_input.h"
#include "net.h"
#include "lang.h"
#include "os_script.h"
static void copy_str(char *dst, const char *src);
void reset_idle_timer(void);
static void save_cursor_bg(int x, int y, unsigned int *bg);
static void restore_cursor_bg(int x, int y, unsigned int *bg);
static void draw_cursor_sprite(int x, int y);
void *memcpy(void *dst, const void *src, unsigned long n) { char *d = dst; const char *s = src; while (n--) *d++ = *s++; return dst; }

#define UART0_BASE 0x09000000
volatile unsigned int * const UART0_DR = (unsigned int *)(UART0_BASE + 0x00);
volatile unsigned int * const UART0_FR = (unsigned int *)(UART0_BASE + 0x18);
#define FR_RXFE (1 << 4)

extern volatile unsigned int *framebuffer;

static unsigned int term_x = 36;
static unsigned int term_y = 92;
static int gui_input_mode = 0; // 0 = Login/Modal Box, 1 = Black Shell, 2 = Custom Box
static int ui_screen_id = 0;   // 0 = Home, 1 = Calc, 2 = Settings, 3 = Notes List, 4 = Note Editor
static int ui_dropdown_id = 0;
static int dock_is_visible = 0;
static unsigned int custom_box_x = 250;
static unsigned int custom_box_y = 294;

static unsigned long last_activity_tick = 0;
static unsigned long timer_freq = 1000000;
static int ss_timeout_sec = 15;

// =========================================================================
// UNLIMITED MULTI-LINE NOTES STORAGE
// =========================================================================
#define MAX_NOTES 64
#define NOTE_LINES 11
#define NOTE_COLS  54

typedef struct {
    int used;
    char lines[NOTE_LINES][NOTE_COLS + 1];
} NoteDoc;

static NoteDoc notes_db[MAX_NOTES];
static int notes_initialized = 0;
static int active_note_idx = 0;
static int notes_page = 0;

static void c_strcpy(char *dst, const char *src) {
    int i = 0;
    while (src[i] && i < NOTE_COLS) { dst[i] = src[i]; i++; }
    dst[i] = '\0';
}

static int c_strlen(const char *s) {
    int n = 0;
    while (s[n]) n++;
    return n;
}

static void init_notes_once(void) {
    if (notes_initialized) return;
    notes_initialized = 1;
    for (int i = 0; i < MAX_NOTES; i++) {
        notes_db[i].used = 0;
        for (int r = 0; r < NOTE_LINES; r++) notes_db[i].lines[r][0] = '\0';
    }
    notes_db[0].used = 1;
    c_strcpy(notes_db[0].lines[0], "Welcome to jaikuOS Notes!");
    c_strcpy(notes_db[0].lines[1], "Click this note to open the multi-line editor.");
    c_strcpy(notes_db[0].lines[2], "Press Enter for new lines, or '+ New Note' for more.");

    notes_db[1].used = 1;
    c_strcpy(notes_db[1].lines[0], "Shopping & Ideas");
    c_strcpy(notes_db[1].lines[1], "- Build a Paint app next");
    c_strcpy(notes_db[1].lines[2], "- Flash jaikuOS onto Raspberry Pi SD card");
}

int notes_count_used(void) {
    init_notes_once();
    int c = 0;
    for (int i = 0; i < MAX_NOTES; i++) if (notes_db[i].used) c++;
    return c;
}

int notes_create_new(void) {
    init_notes_once();
    for (int i = 0; i < MAX_NOTES; i++) {
        if (!notes_db[i].used) {
            notes_db[i].used = 1;
            for (int r = 0; r < NOTE_LINES; r++) notes_db[i].lines[r][0] = '\0';
            c_strcpy(notes_db[i].lines[0], "Untitled Note");
            active_note_idx = i;
            return i;
        }
    }
    return 0;
}

void notes_delete_active(void) {
    init_notes_once();
    notes_db[active_note_idx].used = 0;
    for (int r = 0; r < NOTE_LINES; r++) notes_db[active_note_idx].lines[r][0] = '\0';
    // Compact remaining notes so list stays clean
    int w = 0;
    for (int r = 0; r < MAX_NOTES; r++) {
        if (notes_db[r].used) {
            if (w != r) {
                notes_db[w] = notes_db[r];
                notes_db[r].used = 0;
            }
            w++;
        }
    }
    if (w == 0) notes_create_new();
    if (active_note_idx >= w) active_note_idx = w - 1;
}

void notes_draw_list(unsigned int accent) {
    init_notes_once();
    int total = notes_count_used();
    int per_page = 5;
    int max_page = (total > 0) ? ((total - 1) / per_page) : 0;
    if (notes_page > max_page) notes_page = max_page;
    if (notes_page < 0) notes_page = 0;

    int start = notes_page * per_page;
    for (int slot = 0; slot < 5; slot++) {
        int idx = start + slot;
        unsigned int y = 148 + (unsigned int)slot * 50;
        if (idx < total && notes_db[idx].used) {
            fb_draw_rrect(165, y, 480, 44, 10, 0x00090D16);
            fb_draw_rrect(175, y + 16, 8, 8, 4, accent);
            const char *title = notes_db[idx].lines[0];
            if (title[0] == '\0') title = "(Empty Note)";
            fb_draw_text(196, y + 14, title, 0x00FFFFFF, 1);
            fb_draw_text(585, y + 14, "Open >", accent, 1);
        } else {
            fb_draw_rrect(165, y, 480, 44, 10, 0x00111827);
            fb_draw_text(196, y + 14, "---", 0x00475569, 1);
        }
    }
}

void notes_draw_editor_content(unsigned int accent, int cur_row, int cur_col, int scale) {
    init_notes_once();
    fb_draw_rrect(155, 138, 490, 270, 12, 0x00090D16);
    int line_h = (scale == 2) ? 32 : 22;
    int max_vis = (scale == 2) ? 7 : NOTE_LINES;

    for (int r = 0; r < max_vis; r++) {
        unsigned int y = 150 + (unsigned int)r * (unsigned int)line_h;
        if (r == cur_row) {
            fb_draw_rrect(162, y - 3, 476, (unsigned int)line_h, 6, 0x00172554);
        }
        fb_draw_text(172, y, notes_db[active_note_idx].lines[r], 0x00F8FAFC, (unsigned int)scale);
    }

    // Draw blinking-style solid cursor bar at (cur_row, cur_col)
    unsigned int cx = 172 + (unsigned int)cur_col * (unsigned int)(9 * scale);
    unsigned int cy = 150 + (unsigned int)cur_row * (unsigned int)line_h;
    if (cx < 632 && cur_row < max_vis) {
        fb_draw_rect(cx, cy, 2, (unsigned int)(16 * scale), accent);
    }
}

// =========================================================================


// =========================================================================
// REAL WI-FI HARDWARE BRIDGE (via QEMU UART0 -> wifi_bridge.py)
// =========================================================================
static char real_ssids[4][40] = {
    "Click Scan Wi-Fi...",
    "MacHost-WiFi",
    "Local-Router-5G",
    "iPhone-Hotspot"
};
static char real_wifi_ip[32] = "0.0.0.0";
static char real_wifi_err[48] = "";

static void uart_send_str(const char *s) {
    while (*s) {
        while (*UART0_FR & (1 << 5)) {}
        *UART0_DR = (unsigned int)(*s++);
    }
}

static int uart_read_line_timeout(char *buf, int max, int timeout_ms) {
    unsigned long start, now;
    asm volatile("mrs %0, cntpct_el0" : "=r"(start));
    unsigned long ticks = (timer_freq / 1000) * (unsigned long)timeout_ms;
    int idx = 0;
    while (1) {
        if (!(*UART0_FR & FR_RXFE)) {
            char c = (char)(*UART0_DR & 0xFF);
            if (c == '\n' || c == '\r') {
                if (idx > 0) { buf[idx] = '\0'; return idx; }
            } else if (idx < max - 1) {
                buf[idx++] = c;
            }
        }
        asm volatile("mrs %0, cntpct_el0" : "=r"(now));
        if ((now - start) > ticks) break;
    }
    buf[idx] = '\0';
    return idx;
}

void wifi_do_real_scan(void) {
    uart_send_str("\n@@WIFI_SCAN@@\n");
    char resp[256];
    int n = uart_read_line_timeout(resp, 256, 9000);
    // Expected: @@SCAN_RES:Net1|Net2|Net3|Net4@@
    if (n > 13 && resp[0] == '@' && resp[1] == '@') {
        char *p = resp + 11; // skip "@@SCAN_RES:"
        int slot = 0, ci = 0;
        while (*p && !(p[0] == '@' && p[1] == '@') && slot < 4) {
            if (*p == '|') {
                real_ssids[slot][ci] = '\0';
                slot++; ci = 0;
            } else if (ci < 38) {
                real_ssids[slot][ci++] = *p;
            }
            p++;
        }
        if (slot < 4) real_ssids[slot][ci] = '\0';
    }
}

int wifi_do_real_join(int slot_idx, const char *pass) {
    if (slot_idx < 0 || slot_idx > 3) slot_idx = 0;
    uart_send_str("\n@@WIFI_JOIN:");
    uart_send_str(real_ssids[slot_idx]);
    uart_send_str(":");
    uart_send_str(pass);
    uart_send_str("@@\n");

    char resp[128];
    while (!(*UART0_FR & FR_RXFE)) { (void)*UART0_DR; }
    int n = uart_read_line_timeout(resp, 128, 20000);
    // Expected: @@JOIN_RES:OK|192.168.x.x@@ or @@JOIN_RES:ERR|reason@@
    if (n > 13 && resp[0] == '@' && resp[1] == '@') {
        char *p = resp + 11; // skip "@@JOIN_RES:"
        if (p[0] == 'O' && p[1] == 'K' && p[2] == '|') {
            p += 3;
            int i = 0;
            while (*p && !(p[0] == '@' && p[1] == '@') && i < 30) real_wifi_ip[i++] = *p++;
            real_wifi_ip[i] = '\0';
            net_set_connected(1);
            return 1;
        } else if (p[0] == 'E' && p[1] == 'R' && p[2] == 'R' && p[3] == '|') {
            p += 4;
            int i = 0;
            while (*p && !(p[0] == '@' && p[1] == '@') && i < 46) real_wifi_err[i++] = *p++;
            real_wifi_err[i] = '\0';
            return 0;
        }
    }
    c_strcpy(real_wifi_err, "Bridge timeout");
    return 0;
}

void wifi_draw_selected_name(unsigned int x, unsigned int y, int slot_idx, unsigned int color) {
    if (slot_idx < 0 || slot_idx > 3) slot_idx = 0;
    fb_draw_text(x, y, real_ssids[slot_idx], color, 1);
}

void wifi_draw_dropdown_items(unsigned int x, unsigned int y) {
    for (int i = 0; i < 4; i++) {
        fb_draw_text(x, y + (unsigned int)i * 32, real_ssids[i], 0x00FFFFFF, 1);
    }
}

void wifi_draw_status_line(unsigned int x, unsigned int y, int connected, int slot_idx) {
    if (connected) {
        fb_draw_text(x, y, "Connected: ", 0x004ADE80, 1);
        fb_draw_text(x + 99, y, real_ssids[slot_idx], 0x00FFFFFF, 1);
        fb_draw_text(x + 280, y, "IP: ", 0x0094A3B8, 1);
        fb_draw_text(x + 316, y, real_wifi_ip, 0x0038BDF8, 1);
    } else if (real_wifi_err[0] != '\0') {
        fb_draw_text(x, y, "Wi-Fi Error: ", 0x00F87171, 1);
        fb_draw_text(x + 117, y, real_wifi_err, 0x00F87171, 1);
    } else {
        fb_draw_text(x, y, "Wi-Fi Disconnected (Click Scan Wi-Fi)", 0x0094A3B8, 1);
    }
}


// =========================================================================
// STYLED CSS BOX & CARD WEB RENDERER (784x478, 60 FPS, Zero Mouse Lag)
// =========================================================================
typedef struct {
    char kind[6];   // HERO, H2, CARD, BTN, LNK, TXT
    char text[84];
    char href[180];
} FastBlock;

static char web_page_title[72] = "jaikuWeb Styled Browser";
static int  web_dark_theme = 1;
static FastBlock web_blocks[40];
static int web_block_count = 4;
static int web_scroll_idx = 0;
static int web_inited = 0;
static char web_clicked_href[180] = "";

static void init_web_once(void) {
    if (web_inited) return;
    web_inited = 1;
    c_strcpy(web_blocks[0].kind, "HERO");
    c_strcpy(web_blocks[0].text, "jaikuWeb Styled Engine");
    web_blocks[0].href[0] = '\0';

    c_strcpy(web_blocks[1].kind, "CARD");
    c_strcpy(web_blocks[1].text, "Renders CSS hero banners, rounded cards, pill buttons & dark/light themes.");
    web_blocks[1].href[0] = '\0';

    c_strcpy(web_blocks[2].kind, "BTN");
    c_strcpy(web_blocks[2].text, "Search DuckDuckGo ->");
    copy_str(web_blocks[2].href, "https://duckduckgo.com");

    c_strcpy(web_blocks[3].kind, "LNK");
    c_strcpy(web_blocks[3].text, "Browse Hacker News Front Page");
    copy_str(web_blocks[3].href, "https://ycombinator.com");
}

void web_do_fetch_mode(const char *url, int mode) {
    init_web_once();
    if (mode == -999) {
        uart_send_str("\n@@CHROME_POP:");
        uart_send_str(url);
        uart_send_str("@@\n");
        return;
    }

    reset_idle_timer();
    while (!(*UART0_FR & FR_RXFE)) { (void)*UART0_DR; }
    uart_send_str("\n@@FAST_WEB:");
    uart_send_str(url);
    uart_send_str("@@\n");

    char resp[8192];
    int n = uart_read_line_timeout(resp, 8192, 7000);
    reset_idle_timer();

    if (n > 12 && resp[0] == '@' && resp[1] == '@') {
        char *p = resp + 11; // skip "@@FAST_RES:"
        if (p[0] == 'O' && p[1] == 'K' && p[2] == '|') {
            p += 3;
            web_dark_theme = (p[0] == 'D') ? 1 : 0;
            while (*p && *p != '|') p++;
            if (*p == '|') p++;

            int ti = 0;
            while (*p && *p != '|' && !(p[0] == '@' && p[1] == '@') && ti < 68) {
                web_page_title[ti++] = *p++;
            }
            web_page_title[ti] = '\0';
            if (*p == '|') p++;

            int row = 0;
            while (*p && !(p[0] == '@' && p[1] == '@') && row < 40) {
                int ki = 0;
                while (*p && *p != '~' && *p != '|' && !(p[0] == '@' && p[1] == '@') && ki < 5) {
                    web_blocks[row].kind[ki++] = *p++;
                }
                web_blocks[row].kind[ki] = '\0';
                if (*p == '~') p++;

                int ci = 0;
                while (*p && *p != '~' && *p != '|' && !(p[0] == '@' && p[1] == '@') && ci < 78) {
                    web_blocks[row].text[ci++] = *p++;
                }
                web_blocks[row].text[ci] = '\0';
                if (*p == '~') p++;

                int hi = 0;
                while (*p && *p != '|' && !(p[0] == '@' && p[1] == '@') && hi < 178) {
                    web_blocks[row].href[hi++] = *p++;
                }
                web_blocks[row].href[hi] = '\0';
                if (*p == '|') p++;
                row++;
            }
            web_block_count = (row > 0) ? row : 1;
            web_scroll_idx = 0;
            return;
        } else if (p[0] == 'E' && p[1] == 'R' && p[2] == 'R' && p[3] == '|') {
            p += 4;
            web_dark_theme = 1;
            c_strcpy(web_page_title, "Connection Error");
            c_strcpy(web_blocks[0].kind, "CARD");
            int ci = 0;
            while (*p && !(p[0] == '@' && p[1] == '@') && ci < 78) web_blocks[0].text[ci++] = *p++;
            web_blocks[0].text[ci] = '\0';
            web_blocks[0].href[0] = '\0';
            web_block_count = 1;
            web_scroll_idx = 0;
            return;
        }
    }
    c_strcpy(web_page_title, "Request Timed Out");
    c_strcpy(web_blocks[0].kind, "CARD");
    c_strcpy(web_blocks[0].text, "Could not reach website. Try again or click 'Chrome'.");
    web_blocks[0].href[0] = '\0';
    web_block_count = 1;
    web_scroll_idx = 0;
}

void web_do_fetch(const char *url) {
    web_do_fetch_mode(url, 0);
}

void web_send_scroll(int dy) {
    if (dy > 0) {
        if (web_scroll_idx + 2 < web_block_count) web_scroll_idx += 2;
    } else if (dy < 0) {
        web_scroll_idx -= 2;
        if (web_scroll_idx < 0) web_scroll_idx = 0;
    }
}

void web_draw_page(int scroll, unsigned int accent) {
    (void)scroll;
    init_web_once();

    unsigned int page_bg   = web_dark_theme ? 0x000B1120 : 0x00F1F5F9;
    unsigned int bar_bg    = web_dark_theme ? 0x001E293B : 0x00E2E8F0;
    unsigned int title_col = web_dark_theme ? 0x00F8FAFC : 0x000F172A;
    unsigned int card_bg   = web_dark_theme ? 0x00162032 : 0x00FFFFFF;
    unsigned int text_col  = web_dark_theme ? 0x00CBD5E1 : 0x00334155;

    // Browser window frame + tab header
    fb_draw_rrect(8, 112, 784, 478, 14, page_bg);
    fb_draw_rrect(8, 112, 784, 30, 10, bar_bg);
    fb_draw_text(24, 120, web_page_title, title_col, 1);

    fb_draw_rrect(556, 115, 224, 24, 12, page_bg);
    fb_draw_text(570, 119, "Search the web...", text_col, 1);
    unsigned int y = 152; int col = 0;
    for (int i = web_scroll_idx; i < web_block_count && y < 545; i++) {
        const char *kd = web_blocks[i].kind;
        const char *tx = web_blocks[i].text;
        if (kd[0] == 'H' && kd[1] == 'E') {
            // CSS Hero Banner
            fb_draw_rrect(20, y, 760, 44, 10, 0x001E3A8A);
            fb_draw_rect(20, y, 6, 44, accent);
            fb_draw_text(36, y + 8, tx, 0x00FFFFFF, 2);
            y += 52;
        } else if (kd[0] == 'H' && kd[1] == '2') {
            fb_draw_text(24, y + 2, tx, accent, 1);
            fb_draw_rect(24, y + 20, 180, 2, accent);
            y += 28;
        } else if (kd[0] == 'C' && kd[1] == 'A') {
            // CSS Rounded Card with left accent bar
            fb_draw_rrect(20, y, 760, 28, 8, card_bg);
            fb_draw_rect(20, y + 4, 4, 20, accent);
            fb_draw_text(34, y + 6, tx, title_col, 1);
            y += 34;
        } else if (kd[0] == 'B' && kd[1] == 'T') {
            // CSS Pill CTA Button
            fb_draw_rrect(24, y, 340, 28, 14, accent);
            fb_draw_text(40, y + 6, tx, 0x00090D16, 1);
            y += 34;
        } else {
            unsigned int cx = (col == 0) ? 20 : 406;
            fb_draw_rrect(cx, y, 374, 44, 8, card_bg);
            char st[40]; int si = 0;
            while (tx[si] && si < 38) { st[si] = tx[si]; si++; }
            st[si] = '\0';
            fb_draw_text(cx + 12, y + 14, st, (kd[0] == 'L') ? accent : text_col, 1);
            if (col == 0) col = 1; else { col = 0; y += 52; }
        }
    }
}

void web_send_click(int vx, int vy) {
    (void)vx;
    int screen_y = vy + 112;
    unsigned int y = 152;
    for (int i = web_scroll_idx; i < web_block_count && y < 562; i++) {
        const char *kd = web_blocks[i].kind;
        unsigned int h = 22;
        if (kd[0] == 'H' && kd[1] == 'E') h = 52;
        else if (kd[0] == 'H' && kd[1] == '2') h = 28;
        else if (kd[0] == 'C' && kd[1] == 'A') h = 34;
        else if (kd[0] == 'B' && kd[1] == 'T') h = 34;
        else if (kd[0] == 'L' && kd[1] == 'N') h = 28;

        int is_clickable = ((kd[0] == 'L' && kd[1] == 'N') || (kd[0] == 'B' && kd[1] == 'T'));
        if (screen_y >= (int)y && screen_y <= (int)(y + h) && is_clickable && web_blocks[i].href[0] != '\0') {
            copy_str(web_clicked_href, web_blocks[i].href);
            web_do_fetch_mode(web_clicked_href, 0);
            return;
        }
        y += h;
    }
}

const char *web_get_clicked_href(void) { return web_clicked_href; }

// PERSISTENT DISK STORAGE (jaiku_data.json via UART0 Bridge)
// =========================================================================
void persist_save_kv(const char *key, const char *val) {
    uart_send_str("\n@@SAVE_KV:");
    uart_send_str(key);
    uart_send_str("=");
    uart_send_str(val);
    uart_send_str("@@\n");
}

void persist_load_kv(const char *key, char *out_buf, int max) {
    while (!(*UART0_FR & FR_RXFE)) { (void)*UART0_DR; }
    uart_send_str("\n@@LOAD_KV:");
    uart_send_str(key);
    uart_send_str("@@\n");

    char resp[512];
    int n = uart_read_line_timeout(resp, 512, 1500);
    // Expected: @@KV_RES:value@@
    if (n > 10 && resp[0] == '@' && resp[1] == '@') {
        char *p = resp + 9; // skip "@@KV_RES:"
        int i = 0;
        while (*p && !(p[0] == '@' && p[1] == '@') && i < max - 1) {
            out_buf[i++] = *p++;
        }
        out_buf[i] = '\0';
        return;
    }
    out_buf[0] = '\0';
}

void persist_save_all_notes(void) {
    init_notes_once();
    int total = notes_count_used();
    char num[4];
    num[0] = '0' + (total / 10);
    num[1] = '0' + (total % 10);
    num[2] = '\0';
    persist_save_kv("notes_count", num);

    for (int n = 0; n < total && n < 16; n++) {
        for (int r = 0; r < NOTE_LINES; r++) {
            char key[16];
            key[0] = 'n'; key[1] = '_';
            key[2] = '0' + (n / 10); key[3] = '0' + (n % 10);
            key[4] = '_';
            key[5] = '0' + (r / 10); key[6] = '0' + (r % 10);
            key[7] = '\0';
            persist_save_kv(key, notes_db[n].lines[r]);
        }
    }
}

void persist_load_all_notes(void) {
    char cnt_str[16];
    persist_load_kv("notes_count", cnt_str, 16);
    if (cnt_str[0] >= '0' && cnt_str[0] <= '9' && cnt_str[1] >= '0' && cnt_str[1] <= '9') {
        int total = (cnt_str[0] - '0') * 10 + (cnt_str[1] - '0');
        if (total > 0 && total <= 16) {
            notes_initialized = 1;
            for (int i = 0; i < MAX_NOTES; i++) {
                notes_db[i].used = (i < total) ? 1 : 0;
                for (int r = 0; r < NOTE_LINES; r++) notes_db[i].lines[r][0] = '\0';
            }
            for (int n = 0; n < total; n++) {
                for (int r = 0; r < NOTE_LINES; r++) {
                    char key[16];
                    key[0] = 'n'; key[1] = '_';
                    key[2] = '0' + (n / 10); key[3] = '0' + (n % 10);
                    key[4] = '_';
                    key[5] = '0' + (r / 10); key[6] = '0' + (r % 10);
                    key[7] = '\0';
                    persist_load_kv(key, notes_db[n].lines[r], NOTE_COLS + 1);
                }
            }
        }
    }
}

void set_ui_context(int screen_id, int dropdown_id) {
    ui_screen_id = screen_id;
    ui_dropdown_id = dropdown_id;
}

void reset_idle_timer(void) {
    asm volatile("mrs %0, cntpct_el0" : "=r"(last_activity_tick));
}

int get_idle_seconds(void) {
    unsigned long now;
    asm volatile("mrs %0, cntpct_el0" : "=r"(now));
    if (timer_freq == 0) return 0;
    return (int)((now - last_activity_tick) / timer_freq);
}

void set_screensaver_timeout(int sec) {
    ss_timeout_sec = sec;
    reset_idle_timer();
}

static char poll_any_key(void) {
    char c = input_get_char();
    if (c != 0) {
        reset_idle_timer();
        return c;
    }
    if (!(*UART0_FR & FR_RXFE)) {
        reset_idle_timer();
        return (char)(*UART0_DR & 0xFF);
    }
    return 0;
}

static void delay_ms_raw(int ms) {
    unsigned long start, now;
    asm volatile("mrs %0, cntpct_el0" : "=r"(start));
    unsigned long ticks = (timer_freq / 1000) * (unsigned long)ms;
    do {
        input_poll();
        asm volatile("mrs %0, cntpct_el0" : "=r"(now));
    } while ((now - start) < ticks);
}

void run_bouncing_j_screensaver(void) {
    int bx = 360, by = 260;
    int vx = 5, vy = 4;
    int radius = 36;

    fb_draw_rect(0, 0, 800, 600, 0x0005080F);
    fb_draw_text(275, 560, "Move mouse or press any key to wake", 0x00475569, 1);
    delay_ms_raw(300);
    input_clear_click();
    while (poll_any_key() != 0) {}

    while (1) {
        fb_draw_rect((unsigned int)(bx - radius - 2), (unsigned int)(by - radius - 2),
                     (unsigned int)(radius * 2 + 4), (unsigned int)(radius * 2 + 4), 0x0005080F);

        bx += vx;
        by += vy;

        if (bx - radius <= 10)  { bx = 10 + radius;  vx = -vx; }
        if (bx + radius >= 790) { bx = 790 - radius; vx = -vx; }
        if (by - radius <= 10)  { by = 10 + radius;  vy = -vy; }
        if (by + radius >= 545) { by = 545 - radius; vy = -vy; }

        fb_draw_rrect((unsigned int)(bx - radius), (unsigned int)(by - radius),
                      (unsigned int)(radius * 2), (unsigned int)(radius * 2), (unsigned int)radius, 0x000284C7);
        fb_draw_rrect((unsigned int)(bx - radius + 4), (unsigned int)(by - radius + 4),
                      (unsigned int)((radius - 4) * 2), (unsigned int)((radius - 4) * 2), (unsigned int)(radius - 4), 0x0038BDF8);
        fb_draw_text((unsigned int)(bx - 10), (unsigned int)(by - 18), "J", 0x00FFFFFF, 2);

        delay_ms_raw(16);

        if ((input_idle_ms() < 50) || poll_any_key() != 0) {
            reset_idle_timer();
            return;
        }
    }
}

void gui_console_reset(void) {
    term_x = 36;
    term_y = 92;
}

void gui_console_print(const char *str) {
    while (*str) {
        if (*str == '\n') {
            term_x = 36;
            term_y += 22;
            if (term_y > 495) {
                fb_draw_rect(20, 76, 760, 440, 0x00000000);
                term_y = 92;
            }
        } else {
            fb_draw_char(term_x, term_y, *str, 0x00E2E8F0, 1);
            term_x += 9;
            if (term_x > 755) {
                term_x = 36;
                term_y += 22;
            }
        }
        str++;
    }
}

static void save_cursor_bg(int x, int y, unsigned int *bg) {
    for (int dy = 0; dy < 12; dy++) {
        for (int dx = 0; dx < 12; dx++) {
            int px = x + dx, py = y + dy;
            if (framebuffer && px >= 0 && px < 800 && py >= 0 && py < 600) {
                bg[dy * 12 + dx] = framebuffer[py * 800 + px];
            }
        }
    }
}

static void restore_cursor_bg(int x, int y, unsigned int *bg) {
    for (int dy = 0; dy < 12; dy++) {
        for (int dx = 0; dx < 12; dx++) {
            int px = x + dx, py = y + dy;
            if (framebuffer && px >= 0 && px < 800 && py >= 0 && py < 600) {
                framebuffer[py * 800 + px] = bg[dy * 12 + dx];
            }
        }
    }
}

static void draw_cursor_sprite(int x, int y) {
    fb_draw_rrect((unsigned int)x, (unsigned int)y, 10, 10, 5, 0x0038BDF8);
    fb_draw_rrect((unsigned int)(x + 2), (unsigned int)(y + 2), 6, 6, 3, 0x00FFFFFF);
}

static void copy_str(char *dst, const char *src) {
    while (*src) *dst++ = *src++;
    *dst = '\0';
}

static int in_box(int mx, int my, int x, int y, int w, int h) {
    return (mx >= x && mx <= (x + w) && my >= y && my <= (y + h));
}

static int check_global_ui_click(int mx, int my, char *out) {
    if (in_box(mx, my, 650, 20, 122, 36)) { copy_str(out, "logout"); return 1; }
    if (dock_is_visible) {
        if (in_box(mx, my, 232, 534, 52, 46))  { dock_is_visible = 0; copy_str(out, "dock_home");  return 1; }
        if (in_box(mx, my, 302, 534, 52, 46))  { dock_is_visible = 0; copy_str(out, "dock_shell"); return 1; }
        if (in_box(mx, my, 372, 534, 52, 46))  { dock_is_visible = 0; copy_str(out, "dock_calc");  return 1; }
        if (in_box(mx, my, 442, 534, 52, 46))  { dock_is_visible = 0; copy_str(out, "dock_set");   return 1; }
        if (in_box(mx, my, 512, 534, 52, 46))  { dock_is_visible = 0; copy_str(out, "dock_notes"); return 1; }
        if (in_box(mx, my, 582, 534, 52, 46))  { dock_is_visible = 0; copy_str(out, "dock_web");   return 1; }
    }
    return 0;
}

void run_note_editor_gui(unsigned int accent, int scale, char *out_action) {
init_notes_once();
int cur_row = 0;
int cur_col = c_strlen(notes_db[active_note_idx].lines[0]);
int line_h = (scale == 2) ? 32 : 22;
int max_vis = (scale == 2) ? 7 : NOTE_LINES;
notes_draw_editor_content(accent, cur_row, cur_col, scale);
int prev_mx = input_mouse_x();
int prev_my = input_mouse_y();
unsigned int saved_under[12 * 12];
save_cursor_bg(prev_mx, prev_my, saved_under);
draw_cursor_sprite(prev_mx, prev_my);
while (1) {
input_poll();
int mx = input_mouse_x();
int my = input_mouse_y();
if (mx != prev_mx || my != prev_my) {
reset_idle_timer();
restore_cursor_bg(prev_mx, prev_my, saved_under);
prev_mx = mx;
prev_my = my;
save_cursor_bg(prev_mx, prev_my, saved_under);
draw_cursor_sprite(prev_mx, prev_my);
}
if (ss_timeout_sec > 0 && get_idle_seconds() >= ss_timeout_sec) {
restore_cursor_bg(prev_mx, prev_my, saved_under);
run_bouncing_j_screensaver();
copy_str(out_action, "WAKE");
return;
}
if (input_mouse_clicked()) {
reset_idle_timer();
restore_cursor_bg(prev_mx, prev_my, saved_under);
if (check_global_ui_click(mx, my, out_action)) return;
// Editor Top/Bottom Buttons
if (in_box(mx, my, 155, 96, 120, 32))  { persist_save_all_notes();
                copy_str(out_action, "ed_back");  return; }
if (in_box(mx, my, 525, 96, 120, 32))  { copy_str(out_action, "ed_del");   return; }
if (in_box(mx, my, 155, 420, 140, 36)) { copy_str(out_action, "ed_clear"); return; }
if (in_box(mx, my, 505, 420, 140, 36)) { copy_str(out_action, "ed_size");  return; }
// Clicking inside the multi-line paper moves cursor to that exact line & column!
if (in_box(mx, my, 162, 146, 476, 255)) {
int clicked_r = (my - 148) / line_h;
if (clicked_r < 0) clicked_r = 0;
if (clicked_r >= max_vis) clicked_r = max_vis - 1;
cur_row = clicked_r;
int clicked_c = (mx - 172) / (9 * scale);
int len = c_strlen(notes_db[active_note_idx].lines[cur_row]);
if (clicked_c < 0) clicked_c = 0;
if (clicked_c > len) clicked_c = len;
cur_col = clicked_c;
notes_draw_editor_content(accent, cur_row, cur_col, scale);
}
save_cursor_bg(prev_mx, prev_my, saved_under);
draw_cursor_sprite(prev_mx, prev_my);
}
char c = poll_any_key();
if (c != 0) {
restore_cursor_bg(prev_mx, prev_my, saved_under);
if (c == 27) { // Escape -> Save & Back to All Notes
persist_save_all_notes();
                copy_str(out_action, "ed_back");
return;
} else if (c == '\n' || c == '\r') {
// Enter -> Split current line into next line!
if (cur_row + 1 < max_vis) {
// Shift lower lines down by 1
for (int r = max_vis - 1; r > cur_row + 1; r--) {
c_strcpy(notes_db[active_note_idx].lines[r], notes_db[active_note_idx].lines[r - 1]);
}
// Copy remainder of current line to next line
char *cur_line = notes_db[active_note_idx].lines[cur_row];
c_strcpy(notes_db[active_note_idx].lines[cur_row + 1], &cur_line[cur_col]);
cur_line[cur_col] = '\0';
cur_row++;
cur_col = 0;
}
} else if (c == '\b' || c == 127) {
char *cur_line = notes_db[active_note_idx].lines[cur_row];
int len = c_strlen(cur_line);
if (cur_col > 0) {
for (int i = cur_col - 1; i < len; i++) cur_line[i] = cur_line[i + 1];
cur_col--;
} else if (cur_row > 0) {
// Merge current line back up to previous line!
char *prev_line = notes_db[active_note_idx].lines[cur_row - 1];
int prev_len = c_strlen(prev_line);
cur_col = prev_len;
int k = 0;
while (cur_line[k] && (prev_len + k) < NOTE_COLS) {
prev_line[prev_len + k] = cur_line[k];
k++;
}
prev_line[prev_len + k] = '\0';
for (int r = cur_row; r < max_vis - 1; r++) {
c_strcpy(notes_db[active_note_idx].lines[r], notes_db[active_note_idx].lines[r + 1]);
}
notes_db[active_note_idx].lines[max_vis - 1][0] = '\0';
cur_row--;
}
} else if (c >= 32 && c <= 126) {
char *cur_line = notes_db[active_note_idx].lines[cur_row];
int len = c_strlen(cur_line);
if (len < NOTE_COLS - 1) {
for (int i = len; i >= cur_col; i--) cur_line[i + 1] = cur_line[i];
cur_line[cur_col] = c;
cur_col++;
} else if (cur_row + 1 < max_vis) {
// Auto word-wrap to next line!
cur_row++;
cur_col = 0;
char *next_line = notes_db[active_note_idx].lines[cur_row];
int nlen = c_strlen(next_line);
if (nlen < NOTE_COLS - 1) {
for (int i = nlen; i >= 0; i--) next_line[i + 1] = next_line[i];
next_line[0] = c;
cur_col = 1;
}
}
}
notes_draw_editor_content(accent, cur_row, cur_col, scale);
save_cursor_bg(prev_mx, prev_my, saved_under);
draw_cursor_sprite(prev_mx, prev_my);
}
delay_ms_raw(8);
}
}
void wait_ui_click_gui(char *out_buf) {
int prev_mx = input_mouse_x();
int prev_my = input_mouse_y();
unsigned int saved_under[12 * 12];
save_cursor_bg(prev_mx, prev_my, saved_under);
draw_cursor_sprite(prev_mx, prev_my);
while (1) {
input_poll();
int mx = input_mouse_x();
int my = input_mouse_y();
if (mx != prev_mx || my != prev_my) {
reset_idle_timer();
restore_cursor_bg(prev_mx, prev_my, saved_under);
prev_mx = mx;
prev_my = my;
            if (!dock_is_visible && my >= 522) {
                dock_is_visible = 1;
                copy_str(out_buf, "dock_show");
                return;
            }
            if (dock_is_visible && my < 514) {
                dock_is_visible = 0;
                copy_str(out_buf, "dock_hide");
                return;
            }
save_cursor_bg(prev_mx, prev_my, saved_under);
draw_cursor_sprite(prev_mx, prev_my);
}
if (ss_timeout_sec > 0 && get_idle_seconds() >= ss_timeout_sec) {
restore_cursor_bg(prev_mx, prev_my, saved_under);
run_bouncing_j_screensaver();
copy_str(out_buf, "WAKE");
return;
}
char k = poll_any_key();
if (k != 0) {
restore_cursor_bg(prev_mx, prev_my, saved_under);
if (k == 27) { copy_str(out_buf, "dock_home"); return; }
            if (ui_screen_id == 6) {
                if (k == '\n' || k == '\r' || k == '\b' || k == 127 || (k >= 32 && k <= 126)) {
                    (void)k;
                    copy_str(out_buf, "web_typed");
                    return;
                }
            }
if (ui_screen_id == 1) {
if (k >= '0' && k <= '9') {
out_buf[0] = 'k'; out_buf[1] = '_'; out_buf[2] = k; out_buf[3] = '\0';
return;
}
if (k == '+' || k == '-' || k == '*' || k == '/') {
out_buf[0] = 'o'; out_buf[1] = 'p'; out_buf[2] = '_'; out_buf[3] = k; out_buf[4] = '\0';
return;
}
if (k == '=' || k == '\n' || k == '\r') { copy_str(out_buf, "k_="); return; }
if (k == 'c' || k == 'C' || k == '\b' || k == 127) { copy_str(out_buf, "k_C"); return; }
}
save_cursor_bg(prev_mx, prev_my, saved_under);
draw_cursor_sprite(prev_mx, prev_my);
}
        if (input_mouse_clicked()) {
            reset_idle_timer();
            restore_cursor_bg(prev_mx, prev_my, saved_under);
            if (check_global_ui_click(mx, my, out_buf)) return;
        if (ui_screen_id == 0) {
            if (in_box(mx, my, 45,  190, 160, 195)) { copy_str(out_buf, "card_1"); return; }
            if (in_box(mx, my, 228, 190, 160, 195)) { copy_str(out_buf, "card_2"); return; }
            if (in_box(mx, my, 412, 190, 160, 195)) { copy_str(out_buf, "card_3"); return; }
            if (in_box(mx, my, 595, 190, 160, 195)) { copy_str(out_buf, "card_4"); return; }
        }
        if (ui_screen_id == 1) {
            if (ui_dropdown_id == 1) {
                if (in_box(mx, my, 415, 146, 175, 32)) { copy_str(out_buf, "cmode_std"); return; }
                if (in_box(mx, my, 415, 178, 175, 32)) { copy_str(out_buf, "cmode_sqr"); return; }
                if (in_box(mx, my, 415, 210, 175, 32)) { copy_str(out_buf, "cmode_dbl"); return; }
                copy_str(out_buf, "dd_close"); return;
            }
            if (in_box(mx, my, 415, 114, 175, 32)) { copy_str(out_buf, "dd_calc"); return; }
            if (in_box(mx, my, 215, 245, 85, 50)) { copy_str(out_buf, "k_7"); return; }
            if (in_box(mx, my, 310, 245, 85, 50)) { copy_str(out_buf, "k_8"); return; }
            if (in_box(mx, my, 405, 245, 85, 50)) { copy_str(out_buf, "k_9"); return; }
            if (in_box(mx, my, 500, 245, 85, 50)) { copy_str(out_buf, "op_/"); return; }
            if (in_box(mx, my, 215, 303, 85, 50)) { copy_str(out_buf, "k_4"); return; }
            if (in_box(mx, my, 310, 303, 85, 50)) { copy_str(out_buf, "k_5"); return; }
            if (in_box(mx, my, 405, 303, 85, 50)) { copy_str(out_buf, "k_6"); return; }
            if (in_box(mx, my, 500, 303, 85, 50)) { copy_str(out_buf, "op_*"); return; }
            if (in_box(mx, my, 215, 361, 85, 50)) { copy_str(out_buf, "k_1"); return; }
            if (in_box(mx, my, 310, 361, 85, 50)) { copy_str(out_buf, "k_2"); return; }
            if (in_box(mx, my, 405, 361, 85, 50)) { copy_str(out_buf, "k_3"); return; }
            if (in_box(mx, my, 500, 361, 85, 50)) { copy_str(out_buf, "op_-"); return; }
            if (in_box(mx, my, 215, 419, 85, 50)) { copy_str(out_buf, "k_C"); return; }
            if (in_box(mx, my, 310, 419, 85, 50)) { copy_str(out_buf, "k_0"); return; }
            if (in_box(mx, my, 405, 419, 85, 50)) { copy_str(out_buf, "k_="); return; }
            if (in_box(mx, my, 500, 419, 85, 50)) { copy_str(out_buf, "op_+"); return; }
        }
        if (ui_screen_id == 2) {
            if (ui_dropdown_id == 2) {
                if (in_box(mx, my, 360, 188, 260, 32)) { copy_str(out_buf, "theme_1"); return; }
                if (in_box(mx, my, 360, 220, 260, 32)) { copy_str(out_buf, "theme_2"); return; }
                if (in_box(mx, my, 360, 252, 260, 32)) { copy_str(out_buf, "theme_3"); return; }
                if (in_box(mx, my, 360, 284, 260, 32)) { copy_str(out_buf, "theme_4"); return; }
                copy_str(out_buf, "dd_close"); return;
            }
            if (ui_dropdown_id == 3) {
                if (in_box(mx, my, 360, 240, 260, 32)) { copy_str(out_buf, "ss_15"); return; }
                if (in_box(mx, my, 360, 272, 260, 32)) { copy_str(out_buf, "ss_30"); return; }
                if (in_box(mx, my, 360, 304, 260, 32)) { copy_str(out_buf, "ss_60"); return; }
                if (in_box(mx, my, 360, 336, 260, 32)) { copy_str(out_buf, "ss_0");  return; }
                copy_str(out_buf, "dd_close"); return;
            }
            if (ui_dropdown_id == 5) {
                if (in_box(mx, my, 360, 292, 260, 32)) { copy_str(out_buf, "wifi_net_0"); return; }
                if (in_box(mx, my, 360, 324, 260, 32)) { copy_str(out_buf, "wifi_net_1"); return; }
                if (in_box(mx, my, 360, 356, 260, 32)) { copy_str(out_buf, "wifi_net_2"); return; }
                if (in_box(mx, my, 360, 388, 260, 32)) { copy_str(out_buf, "wifi_net_3"); return; }
                copy_str(out_buf, "dd_close"); return;
            }
            if (in_box(mx, my, 360, 154, 260, 34)) { copy_str(out_buf, "dd_theme");  return; }
            if (in_box(mx, my, 360, 206, 260, 34)) { copy_str(out_buf, "dd_ss");     return; }
            if (in_box(mx, my, 360, 258, 260, 34)) { copy_str(out_buf, "dd_wifi");   return; }
            if (in_box(mx, my, 180, 322, 135, 36)) { copy_str(out_buf, "wifi_scan"); return; }
            if (in_box(mx, my, 325, 322, 145, 36)) { copy_str(out_buf, "wifi_tog");  return; }
            if (in_box(mx, my, 480, 322, 140, 36)) { copy_str(out_buf, "wifi_test"); return; }
            if (in_box(mx, my, 180, 376, 210, 36)) { copy_str(out_buf, "btn_pass");  return; }
            if (in_box(mx, my, 410, 376, 210, 36)) { copy_str(out_buf, "btn_prev");  return; }
        }
        if (ui_screen_id == 3) {
            int total = notes_count_used();
            int start_idx = notes_page * 5;
            if (my >= 148 && my <= 394) {
                for (int slot = 0; slot < 5; slot++) {
                    int idx = start_idx + slot;
                    int y = 148 + slot * 50;
                    if (idx < total && in_box(mx, my, 165, y, 480, 44)) {
                        active_note_idx = idx;
                        copy_str(out_buf, "open_note");
                        return;
                    }
                }
            }
            if (in_box(mx, my, 165, 418, 150, 38)) { notes_create_new(); copy_str(out_buf, "open_note"); return; }
            if (in_box(mx, my, 355, 418, 130, 38)) { if (notes_page > 0) notes_page--; copy_str(out_buf, "page_prev"); return; }
            if (in_box(mx, my, 505, 418, 140, 38)) { if ((notes_page + 1) * 5 < total) notes_page++; copy_str(out_buf, "page_next"); return; }
        }
        if (ui_screen_id == 6) {
            if (ui_dropdown_id == 6) {
                if (in_box(mx, my, 468, 106, 134, 32)) { copy_str(out_buf, "bm_1"); return; }
                if (in_box(mx, my, 468, 138, 134, 32)) { copy_str(out_buf, "bm_2"); return; }
                if (in_box(mx, my, 468, 170, 134, 32)) { copy_str(out_buf, "bm_3"); return; }
                if (in_box(mx, my, 468, 202, 134, 32)) { copy_str(out_buf, "bm_4"); return; }
                copy_str(out_buf, "dd_close"); return;
            }
            if (in_box(mx, my, 12,  68, 392, 34)) { copy_str(out_buf, "web_url");  return; }
            if (in_box(mx, my, 410, 68, 52,  34)) { copy_str(out_buf, "web_rel");  return; }
            if (in_box(mx, my, 468, 68, 134, 34)) { copy_str(out_buf, "dd_bm");    return; }
            if (in_box(mx, my, 608, 68, 76,  34)) { copy_str(out_buf, "web_type"); return; }
            if (in_box(mx, my, 690, 68, 98,  34)) { copy_str(out_buf, "web_pop");  return; }

            if (in_box(mx, my, 8, 112, 784, 478)) {
                web_send_click(mx - 8, my - 112);
                copy_str(out_buf, "web_interacted");
                return;
            }
        }

        save_cursor_bg(prev_mx, prev_my, saved_under);
draw_cursor_sprite(prev_mx, prev_my);
}
}
delay_ms_raw(8);
}
void notes_clear_active(void) {
init_notes_once();
for (int r = 0; r < NOTE_LINES; r++) notes_db[active_note_idx].lines[r][0] = '\0';
}
void read_line_gui(char *buf, int max, int mask) {
int idx = 0;
unsigned int bx = (gui_input_mode == 2) ? custom_box_x : 250;
unsigned int by = (gui_input_mode == 2) ? custom_box_y : 294;
if (gui_input_mode == 1) {
fb_draw_text(term_x, term_y, "jaikuOS > ", 0x0038BDF8, 1);
term_x += 90;
}
int prev_mx = input_mouse_x();
int prev_my = input_mouse_y();
unsigned int saved_under[12 * 12];
save_cursor_bg(prev_mx, prev_my, saved_under);
draw_cursor_sprite(prev_mx, prev_my);
while (1) {
input_poll();
int mx = input_mouse_x();
int my = input_mouse_y();
if (mx != prev_mx || my != prev_my) {
reset_idle_timer();
restore_cursor_bg(prev_mx, prev_my, saved_under);
prev_mx = mx;
prev_my = my;
save_cursor_bg(prev_mx, prev_my, saved_under);
draw_cursor_sprite(prev_mx, prev_my);
}
if (input_mouse_clicked()) {
reset_idle_timer();
restore_cursor_bg(prev_mx, prev_my, saved_under);
if (gui_input_mode != 0 && check_global_ui_click(mx, my, buf)) {
if (gui_input_mode == 1) gui_console_print("\n");
return;
}
save_cursor_bg(prev_mx, prev_my, saved_under);
draw_cursor_sprite(prev_mx, prev_my);
}
if (gui_input_mode != 0 && ss_timeout_sec > 0 && get_idle_seconds() >= ss_timeout_sec) {
restore_cursor_bg(prev_mx, prev_my, saved_under);
run_bouncing_j_screensaver();
copy_str(buf, "WAKE");
return;
}
char c = poll_any_key();
if (c == 0) {
delay_ms_raw(8);
continue;
}
restore_cursor_bg(prev_mx, prev_my, saved_under);
if (c == '\n' || c == '\r') {
buf[idx] = '\0';
if (gui_input_mode == 1) gui_console_print("\n");
return;
}
else if (c == '\b' || c == 127) {
if (idx > 0) {
idx--;
if (gui_input_mode == 0 || gui_input_mode == 2) {
fb_draw_rect(bx + (unsigned int)idx * 10, by, 12, 18, 0x001E293B);
} else {
if (term_x >= 135) {
term_x -= 9;
fb_draw_rect(term_x, term_y, 9, 16, 0x00000000);
}
}
}
}
else if (idx < max - 1 && c >= 32 && c <= 126) {
buf[idx] = c;
char display_char = mask ? '*' : c;
if (gui_input_mode == 0 || gui_input_mode == 2) {
fb_draw_char(bx + (unsigned int)idx * 10, by, display_char, 0x00FFFFFF, 1);
} else {
fb_draw_char(term_x, term_y, display_char, 0x00FFFFFF, 1);
term_x += 9;
}
idx++;
}
save_cursor_bg(prev_mx, prev_my, saved_under);
draw_cursor_sprite(prev_mx, prev_my);
}
}
void set_shell_mode(int mode) {
gui_input_mode = mode;
if (mode == 1) gui_console_reset();
if (mode == 2) { custom_box_x = 180; custom_box_y = 430; }
}
void kernel_main(void) {
asm volatile("mrs %0, cntfrq_el0" : "=r"(timer_freq));
reset_idle_timer();
fb_init(800, 600);
input_init();
    net_init();
os_lua[os_lua_len - 1] = '\0';
lang_eval((const char *)os_lua);
while (1) { }
}
