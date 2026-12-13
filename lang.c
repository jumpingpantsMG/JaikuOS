#include "lang.h"
#include "fb.h"
#include "virtio_input.h"
#include "net.h"
extern void persist_save_kv(const char *key, const char *val);
extern void persist_load_kv(const char *key, char *out_buf, int max);
extern void persist_save_all_notes(void);
extern void web_do_fetch(const char *url);
extern void web_do_fetch_mode(const char *url, int raw_mode);
extern const char *web_get_clicked_href(void);
extern void web_draw_page(int scroll, unsigned int accent);
extern void wifi_do_real_scan(void);
extern int wifi_do_real_join(int slot_idx, const char *pass);
extern void wifi_draw_selected_name(unsigned int x, unsigned int y, int slot_idx, unsigned int color);
extern void wifi_draw_dropdown_items(unsigned int x, unsigned int y);
extern void wifi_draw_status_line(unsigned int x, unsigned int y, int connected, int slot_idx);

extern void read_line_gui(char *buf, int max, int mask);
extern void gui_console_print(const char *str);
extern void set_shell_mode(int mode);
extern void run_bouncing_j_screensaver(void);
extern int get_idle_seconds(void);
extern void reset_idle_timer(void);
extern void set_screensaver_timeout(int sec);
extern void wait_ui_click_gui(char *out_buf);
extern void set_ui_context(int screen_id, int dropdown_id);
extern void notes_draw_list(unsigned int accent);
extern void run_note_editor_gui(unsigned int accent, int scale, char *out_action);
extern void notes_clear_active(void);
extern void notes_delete_active(void);

#define MAX_VARS 64
#define MAX_FUNCS 24
#define MAX_STR_LEN 1024
#define MAX_NAME_LEN 32

typedef struct
{
    char name[MAX_NAME_LEN];
    int is_str;
    int int_val;
    char str_val[MAX_STR_LEN];
    int used;
} Variable;

typedef struct
{
    char name[MAX_NAME_LEN];
    const char *body;
    int used;
} Function;

static Variable vars[MAX_VARS];
static Function funcs[MAX_FUNCS];
static unsigned int rng_seed = 123456789;

static int str_eq(const char *a, const char *b)
{
    while (*a && *b)
    {
        if (*a != *b)
            return 0;
        a++;
        b++;
    }
    return *a == *b;
}

static void str_copy(char *dst, const char *src, int max)
{
    int i = 0;
    while (src[i] && i < max - 1)
    {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static void int_to_str(int num, char *buf)
{
    if (num == 0)
    {
        buf[0] = '0';
        buf[1] = '\0';
        return;
    }
    int i = 0, neg = 0;
    if (num < 0)
    {
        neg = 1;
        num = -num;
    }
    char tmp[16];
    int ti = 0;
    while (num > 0)
    {
        tmp[ti++] = '0' + (num % 10);
        num /= 10;
    }
    if (neg)
        buf[i++] = '-';
    while (ti > 0)
        buf[i++] = tmp[--ti];
    buf[i] = '\0';
}

static int rand_range(int min, int max)
{
    rng_seed = rng_seed * 1664525 + 1013904223;
    if (max <= min)
        return min;
    return min + (int)((rng_seed >> 8) % (unsigned int)(max - min + 1));
}

static void delay_ms(int ms)
{
    unsigned long freq, start, now;
    asm volatile("mrs %0, cntfrq_el0" : "=r"(freq));
    asm volatile("mrs %0, cntpct_el0" : "=r"(start));
    unsigned long ticks = (freq / 1000) * (unsigned long)ms;
    do
    {
        input_poll();
        asm volatile("mrs %0, cntpct_el0" : "=r"(now));
    } while ((now - start) < ticks);
}

static Variable *find_or_create_var(const char *name)
{
    for (int i = 0; i < MAX_VARS; i++)
    {
        if (vars[i].used && str_eq(vars[i].name, name))
            return &vars[i];
    }
    for (int i = 0; i < MAX_VARS; i++)
    {
        if (!vars[i].used)
        {
            str_copy(vars[i].name, name, MAX_NAME_LEN);
            vars[i].used = 1;
            return &vars[i];
        }
    }
    return 0;
}

static void set_int_var(const char *name, int val)
{
    Variable *v = find_or_create_var(name);
    if (v)
    {
        v->is_str = 0;
        v->int_val = val;
    }
}

static void set_str_var(const char *name, const char *val)
{
    Variable *v = find_or_create_var(name);
    if (v)
    {
        v->is_str = 1;
        str_copy(v->str_val, val, MAX_STR_LEN);
    }
}

static Variable *get_var(const char *name)
{
    for (int i = 0; i < MAX_VARS; i++)
    {
        if (vars[i].used && str_eq(vars[i].name, name))
            return &vars[i];
    }
    return 0;
}

static int get_color_or_int(const char *name, int *out)
{
    if (str_eq(name, "RED"))
    {
        *out = 0x00FF3B30;
        return 1;
    }
    if (str_eq(name, "GREEN"))
    {
        *out = 0x0034C759;
        return 1;
    }
    if (str_eq(name, "BLUE"))
    {
        *out = 0x000A84FF;
        return 1;
    }
    if (str_eq(name, "CYAN"))
    {
        *out = 0x005AC8FA;
        return 1;
    }
    if (str_eq(name, "YELLOW"))
    {
        *out = 0x00FFD60A;
        return 1;
    }
    if (str_eq(name, "MAGENTA"))
    {
        *out = 0x00FF2D55;
        return 1;
    }
    if (str_eq(name, "ORANGE"))
    {
        *out = 0x00FF9F0A;
        return 1;
    }
    if (str_eq(name, "PURPLE"))
    {
        *out = 0x00BF5AF2;
        return 1;
    }
    if (str_eq(name, "WHITE"))
    {
        *out = 0x00FFFFFF;
        return 1;
    }
    if (str_eq(name, "GRAY"))
    {
        *out = 0x002C3444;
        return 1;
    }
    if (str_eq(name, "DARK"))
    {
        *out = 0x00161B26;
        return 1;
    }
    if (str_eq(name, "BLACK"))
    {
        *out = 0x00000000;
        return 1;
    }
    if (str_eq(name, "BG"))
    {
        *out = 0x000F172A;
        return 1;
    }

    Variable *v = get_var(name);
    if (v && !v->is_str)
    {
        *out = v->int_val;
        return 1;
    }
    return 0;
}

static void set_func(const char *name, const char *body)
{
    for (int i = 0; i < MAX_FUNCS; i++)
    {
        if (funcs[i].used && str_eq(funcs[i].name, name))
        {
            funcs[i].body = body;
            return;
        }
    }
    for (int i = 0; i < MAX_FUNCS; i++)
    {
        if (!funcs[i].used)
        {
            str_copy(funcs[i].name, name, MAX_NAME_LEN);
            funcs[i].body = body;
            funcs[i].used = 1;
            return;
        }
    }
}

static const char *get_func(const char *name)
{
    for (int i = 0; i < MAX_FUNCS; i++)
    {
        if (funcs[i].used && str_eq(funcs[i].name, name))
            return funcs[i].body;
    }
    return 0;
}

static const char *src;

static void skip_spaces(void)
{
    while (1)
    {
        while (*src == ' ' || *src == '\t' || *src == '\r' || *src == '\n' || *src == ';')
            src++;
        if (src[0] == '-' && src[1] == '-')
        {
            while (*src && *src != '\n' && *src != '\r')
                src++;
        }
        else
            break;
    }
}

static int is_alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
static int is_digit(char c) { return (c >= '0' && c <= '9'); }

static void read_word(char *buf, int max)
{
    skip_spaces();
    int i = 0;
    while ((is_alpha(*src) || is_digit(*src)) && i < max - 1)
        buf[i++] = *src++;
    buf[i] = '\0';
}

static int peek_word(const char *target)
{
    const char *saved = src;
    char buf[MAX_NAME_LEN];
    read_word(buf, MAX_NAME_LEN);
    src = saved;
    return str_eq(buf, target);
}

static int match_char(char expected)
{
    skip_spaces();
    if (*src == expected)
    {
        src++;
        return 1;
    }
    return 0;
}

static int match_word(const char *expected)
{
    const char *saved = src;
    char buf[MAX_NAME_LEN];
    read_word(buf, MAX_NAME_LEN);
    if (str_eq(buf, expected))
        return 1;
    src = saved;
    return 0;
}

static int parse_expr(void);

static int parse_string_value(char *out_buf, int max)
{
    skip_spaces();
    if (peek_word("str"))
    {
        char dummy[MAX_NAME_LEN];
        read_word(dummy, MAX_NAME_LEN);
        match_char('(');
        int val = parse_expr();
        match_char(')');
        int_to_str(val, out_buf);
        return 1;
    }
    if (match_char('"'))
    {
        int i = 0;
        while (*src && *src != '"')
        {
            if (i < max - 1)
                out_buf[i++] = *src;
            src++;
        }
        out_buf[i] = '\0';
        match_char('"');
        return 1;
    }
    if (is_alpha(*src))
    {
        const char *saved = src;
        char name[MAX_NAME_LEN];
        read_word(name, MAX_NAME_LEN);
        Variable *v = get_var(name);
        if (v && v->is_str)
        {
            str_copy(out_buf, v->str_val, max);
            return 1;
        }
        src = saved;
    }
    return 0;
}

static void skip_lua_block(int stop_at_else)
{
    int depth = 1;
    while (*src && depth > 0)
    {
        skip_spaces();
        if (*src == '\0')
            return;
        if (*src == '"')
        {
            src++;
            while (*src && *src != '"')
                src++;
            if (*src == '"')
                src++;
            continue;
        }
        if (is_alpha(*src))
        {
            char word[MAX_NAME_LEN];
            read_word(word, MAX_NAME_LEN);
            if (str_eq(word, "if") || str_eq(word, "while") || str_eq(word, "for") || str_eq(word, "function"))
                depth++;
            else if (str_eq(word, "else") && depth == 1 && stop_at_else)
                return;
            else if (str_eq(word, "end"))
                depth--;
        }
        else
            src++;
    }
}

static int parse_atom(void)
{
    skip_spaces();
    if (match_char('('))
    {
        int val = parse_expr();
        match_char(')');
        return val;
    }

    int sign = 1;
    if (*src == '-')
    {
        sign = -1;
        src++;
        skip_spaces();
    }

    if (src[0] == '0' && (src[1] == 'x' || src[1] == 'X'))
    {
        src += 2;
        unsigned int val = 0;
        while (1)
        {
            char c = *src;
            if (c >= '0' && c <= '9')
                val = (val << 4) | (c - '0');
            else if (c >= 'a' && c <= 'f')
                val = (val << 4) | (c - 'a' + 10);
            else if (c >= 'A' && c <= 'F')
                val = (val << 4) | (c - 'A' + 10);
            else
                break;
            src++;
        }
        return (int)val * sign;
    }

    if (is_digit(*src))
    {
        int val = 0;
        while (is_digit(*src))
        {
            val = val * 10 + (*src - '0');
            src++;
        }
        return val * sign;
    }

    if (is_alpha(*src))
    {
        char name[MAX_NAME_LEN];
        read_word(name, MAX_NAME_LEN);
        if (str_eq(name, "random"))
        {
            match_char('(');
            int min = parse_expr();
            match_char(',');
            int max = parse_expr();
            match_char(')');
            return rand_range(min, max) * sign;
        }
        if (str_eq(name, "num_input"))
        {
            match_char('(');
            match_char(')');
            char line[32];
            read_line_gui(line, 32, 0);
            int res = 0, s = 1, k = 0;
            if (line[0] == '-')
            {
                s = -1;
                k = 1;
            }
            while (line[k] >= '0' && line[k] <= '9')
            {
                res = res * 10 + (line[k] - '0');
                k++;
            }
            return res * s * sign;
        }
        if (str_eq(name, "mouse_x"))
        {
            match_char('(');
            match_char(')');
            input_poll();
            return input_mouse_x();
        }
        if (str_eq(name, "mouse_y"))
        {
            match_char('(');
            match_char(')');
            input_poll();
            return input_mouse_y();
        }
        if (str_eq(name, "clicked"))
        {
            match_char('(');
            match_char(')');
            return input_mouse_clicked();
        }
        if (str_eq(name, "wifi_join")) {
            match_char('(');
            int idx = parse_expr(); match_char(',');
            char pbuf[MAX_STR_LEN];
            if (!parse_string_value(pbuf, MAX_STR_LEN)) pbuf[0] = '\0';
            match_char(')');
            return wifi_do_real_join(idx, pbuf);
        }
        if (str_eq(name, "net_ping")) { match_char('('); match_char(')'); return net_ping_gateway(); }
        if (str_eq(name, "idle_seconds"))
        {
            match_char('(');
            match_char(')');
            return get_idle_seconds();
        }

        int val = 0;
        if (get_color_or_int(name, &val))
            return val * sign;
    }
    return 0;
}
static int parse_term(void)
{
    int left = parse_atom();
    while (1)
    {
        skip_spaces();
        if (*src == '*')
        {
            src++;
            left *= parse_atom();
        }
        else if (*src == '/')
        {
            src++;
            int r = parse_atom();
            if (r != 0)
                left /= r;
        }
        else if (*src == '%')
        {
            src++;
            int r = parse_atom();
            if (r != 0)
                left %= r;
        }

        else
            break;
    }
    return left;
}
static int parse_expr(void)
{
    int left = parse_term();
    while (1)
    {
        skip_spaces();
        if (*src == '+')
        {
            src++;
            left += parse_term();
        }
        else if (*src == '-')
        {
            src++;
            left -= parse_term();
        }

        else
            break;
    }
    return left;
}
static int eval_condition(void)
{
    char left_str[MAX_STR_LEN], right_str[MAX_STR_LEN];
    if (parse_string_value(left_str, MAX_STR_LEN))
    {
        skip_spaces();
        if (src[0] == '=' && src[1] == '=')
        {
            src += 2;
            if (parse_string_value(right_str, MAX_STR_LEN))
                return str_eq(left_str, right_str);
        }
        if ((src[0] == '~' || src[0] == '!') && src[1] == '=')
        {
            src += 2;
            if (parse_string_value(right_str, MAX_STR_LEN))
                return !str_eq(left_str, right_str);
        }
        return 0;
    }
    int left = parse_expr();
    skip_spaces();
    if (src[0] == '>' && src[1] == '=')
    {
        src += 2;
        return left >= parse_expr();
    }
    if (src[0] == '<' && src[1] == '=')
    {
        src += 2;
        return left <= parse_expr();
    }
    if (src[0] == '=' && src[1] == '=')
    {
        src += 2;
        return left == parse_expr();
    }
    if ((src[0] == '~' || src[0] == '!') && src[1] == '=')
    {
        src += 2;
        return left != parse_expr();
    }
    if (*src == '>')
    {
        src++;
        return left > parse_expr();
    }
    if (*src == '<')
    {
        src++;
        return left < parse_expr();
    }
    return left != 0;
}
static void assign_variable(const char *var_name)
{
    skip_spaces();
    if (peek_word("notes_edit"))
    {
        char fn[MAX_NAME_LEN];
        read_word(fn, MAX_NAME_LEN);
        match_char('(');
        unsigned int acc = (unsigned int)parse_expr();
        match_char(',');
        int sc = parse_expr();
        match_char(')');
        char line[MAX_STR_LEN];
        run_note_editor_gui(acc, sc, line);
        set_str_var(var_name, line);
        return;
    }
    if (peek_word("load_kv")) {
        char fn[MAX_NAME_LEN];
        read_word(fn, MAX_NAME_LEN);
        match_char('(');
        char kbuf[MAX_STR_LEN];
        if (!parse_string_value(kbuf, MAX_STR_LEN)) kbuf[0] = '\0';
        match_char(')');
        char vbuf[MAX_STR_LEN];
        persist_load_kv(kbuf, vbuf, MAX_STR_LEN);
        set_str_var(var_name, vbuf);
        return;
    }
    if (peek_word("wait_click"))
    {
        char fn[MAX_NAME_LEN];
        read_word(fn, MAX_NAME_LEN);
        match_char('(');
        match_char(')');
        char line[MAX_STR_LEN];
        wait_ui_click_gui(line);
        set_str_var(var_name, line);
        return;
    }
    if (peek_word("input") || peek_word("mask_input"))
    {
        char fn[MAX_NAME_LEN];
        read_word(fn, MAX_NAME_LEN);
        match_char('(');
        match_char(')');
        char line[MAX_STR_LEN];
        read_line_gui(line, MAX_STR_LEN, str_eq(fn, "mask_input"));
        set_str_var(var_name, line);
        return;
    }
    char str_val[MAX_STR_LEN];
    if (parse_string_value(str_val, MAX_STR_LEN))
    {
        set_str_var(var_name, str_val);
    }
    else
    {
        set_int_var(var_name, parse_expr());
    }
}
static void eval_lua_block(int stop_at_else);
static void eval_statement(void)
{
    skip_spaces();
    if (*src == '\0' || peek_word("end") || peek_word("else"))
        return;
    char word[MAX_NAME_LEN];
    read_word(word, MAX_NAME_LEN);
    if (str_eq(word, "local"))
    {
        char var_name[MAX_NAME_LEN];
        read_word(var_name, MAX_NAME_LEN);
        if (match_char('='))
            assign_variable(var_name);
    }
    else if (str_eq(word, "function"))
    {
        char fn_name[MAX_NAME_LEN];
        read_word(fn_name, MAX_NAME_LEN);
        match_char('(');
        match_char(')');
        set_func(fn_name, src);
        skip_lua_block(0);
    }
    else if (str_eq(word, "for"))
    {
        char var_name[MAX_NAME_LEN];
        read_word(var_name, MAX_NAME_LEN);
        match_char('=');
        int start_val = parse_expr();
        match_char(',');
        int end_val = parse_expr();
        int step = match_char(',') ? parse_expr() : 1;
        if (!match_word("do"))
            return;
        const char *body_start = src;
        if ((step > 0 && start_val > end_val) || (step < 0 && start_val < end_val) || step == 0)
        {
            skip_lua_block(0);
            return;
        }
        for (int i = start_val; (step > 0) ? (i <= end_val) : (i >= end_val); i += step)
        {
            set_int_var(var_name, i);
            src = body_start;
            eval_lua_block(0);
        }
    }
    else if (str_eq(word, "while"))
    {
        const char *cond_start = src;
        int cond = eval_condition();
        if (!match_word("do"))
            return;
        const char *body_start = src;
        while (cond)
        {
            src = body_start;
            eval_lua_block(0);
            src = cond_start;
            cond = eval_condition();
            match_word("do");
        }
        src = body_start;
        skip_lua_block(0);
    }
    else if (str_eq(word, "if"))
    {
        int cond = eval_condition();
        if (!match_word("then"))
            return;
        if (cond)
        {
            eval_lua_block(1);
            if (match_word("else"))
                skip_lua_block(0);
        }
        else
        {
            skip_lua_block(1);
            if (match_word("else"))
                eval_lua_block(0);
        }
    }
    else if (str_eq(word, "notes_list"))
    {
        match_char('(');
        unsigned int acc = (unsigned int)parse_expr();
        match_char(')');
        notes_draw_list(acc);
    }
    else if (str_eq(word, "notes_clear"))
    {
        match_char('(');
        match_char(')');
        notes_clear_active();
    }
    else if (str_eq(word, "notes_delete"))
    {
        match_char('(');
        match_char(')');
        notes_delete_active();
    }
    else if (str_eq(word, "ui_ctx"))
    {
        match_char('(');
        int sc = parse_expr();
        match_char(',');
        int dd = parse_expr();
        match_char(')');
        set_ui_context(sc, dd);
    }
    else if (str_eq(word, "shell_mode"))
    {
        match_char('(');
        int m = parse_expr();
        match_char(')');
        set_shell_mode(m);
    }
    else if (str_eq(word, "screensaver"))
    {
        match_char('(');
        match_char(')');
        run_bouncing_j_screensaver();
        reset_idle_timer();
    }
        else if (str_eq(word, "web_fetch_raw")) {
        match_char('(');
        char ubuf[MAX_STR_LEN];
        if (!parse_string_value(ubuf, MAX_STR_LEN)) ubuf[0] = '\0';
        match_char(')');
        web_do_fetch_mode(ubuf, 1);
    }
    else if (str_eq(word, "web_follow_link")) {
        match_char('('); match_char(')');
        web_do_fetch_mode(web_get_clicked_href(), 0);
    }
    else if (str_eq(word, "web_pop_chrome")) {
        match_char('(');
        char ubuf[MAX_STR_LEN];
        if (!parse_string_value(ubuf, MAX_STR_LEN)) ubuf[0] = '\0';
        match_char(')');
        web_do_fetch_mode(ubuf, -999);
    }
    else if (str_eq(word, "web_fetch")) {
        match_char('(');
        char ubuf[MAX_STR_LEN];
        if (!parse_string_value(ubuf, MAX_STR_LEN)) ubuf[0] = '\0';
        match_char(')');
        web_do_fetch(ubuf);
    }
    else if (str_eq(word, "web_draw")) {
        match_char('(');
        int sc = parse_expr(); match_char(',');
        int acc = parse_expr(); match_char(')');
        web_draw_page(sc, (unsigned int)acc);
    }
    else if (str_eq(word, "wifi_scan")) {
        match_char('('); match_char(')');
        wifi_do_real_scan();
    }
    else if (str_eq(word, "wifi_sel_draw")) {
        match_char('(');
        int x = parse_expr(); match_char(',');
        int y = parse_expr(); match_char(',');
        int idx = parse_expr(); match_char(',');
        int col = parse_expr(); match_char(')');
        wifi_draw_selected_name((unsigned int)x, (unsigned int)y, idx, (unsigned int)col);
    }
    else if (str_eq(word, "wifi_dd_draw")) {
        match_char('(');
        int x = parse_expr(); match_char(',');
        int y = parse_expr(); match_char(')');
        wifi_draw_dropdown_items((unsigned int)x, (unsigned int)y);
    }
    else if (str_eq(word, "wifi_stat_draw")) {
        match_char('(');
        int x = parse_expr(); match_char(',');
        int y = parse_expr(); match_char(',');
        int conn = parse_expr(); match_char(',');
        int idx = parse_expr(); match_char(')');
        wifi_draw_status_line((unsigned int)x, (unsigned int)y, conn, idx);
    }
    else if (str_eq(word, "net_connect")) {
        match_char('(');
        int en = parse_expr();
        match_char(')');
        net_set_connected(en);
    }
    else if (str_eq(word, "ss_timeout"))
    {
        match_char('(');
        int s = parse_expr();
        match_char(')');
        set_screensaver_timeout(s);
    }
    else if (str_eq(word, "draw"))
    {
        match_char('(');
        int posX = parse_expr();
        match_char(',');
        int posY = parse_expr();
        match_char(',');
        int color = parse_expr();
        match_char(')');
        if (posX >= 0 && posY >= 0)
            fb_draw_pixel((unsigned int)posX, (unsigned int)posY, (unsigned int)color);
    }
    else if (str_eq(word, "rect"))
    {
        match_char('(');
        int posX = parse_expr();
        match_char(',');
        int posY = parse_expr();
        match_char(',');
        int w = parse_expr();
        match_char(',');
        int h = parse_expr();
        match_char(',');
        int color = parse_expr();
        match_char(')');
        if (posX >= 0 && posY >= 0 && w > 0 && h > 0)
            fb_draw_rect((unsigned int)posX, (unsigned int)posY, (unsigned int)w, (unsigned int)h, (unsigned int)color);
    }
    else if (str_eq(word, "rrect"))
    {
        match_char('(');
        int posX = parse_expr();
        match_char(',');
        int posY = parse_expr();
        match_char(',');
        int w = parse_expr();
        match_char(',');
        int h = parse_expr();
        match_char(',');
        int r = parse_expr();
        match_char(',');
        int color = parse_expr();
        match_char(')');
        if (posX >= 0 && posY >= 0 && w > 0 && h > 0)
            fb_draw_rrect((unsigned int)posX, (unsigned int)posY, (unsigned int)w, (unsigned int)h, (unsigned int)r, (unsigned int)color);
    }
    else if (str_eq(word, "glass"))
    {
        match_char('(');
        int posX = parse_expr();
        match_char(',');
        int posY = parse_expr();
        match_char(',');
        int w = parse_expr();
        match_char(',');
        int h = parse_expr();
        match_char(',');
        int r = parse_expr();
        match_char(',');
        int color = parse_expr();
        match_char(',');
        int alpha = parse_expr();
        match_char(')');
        if (posX >= 0 && posY >= 0 && w > 0 && h > 0)
            fb_draw_glass((unsigned int)posX, (unsigned int)posY, (unsigned int)w, (unsigned int)h, (unsigned int)r, (unsigned int)color, (unsigned char)alpha);
    }
    else if (str_eq(word, "grad"))
    {
        match_char('(');
        int posX = parse_expr();
        match_char(',');
        int posY = parse_expr();
        match_char(',');
        int w = parse_expr();
        match_char(',');
        int h = parse_expr();
        match_char(',');
        int c1 = parse_expr();
        match_char(',');
        int c2 = parse_expr();
        match_char(')');
        if (posX >= 0 && posY >= 0 && w > 0 && h > 0)
            fb_draw_gradient((unsigned int)posX, (unsigned int)posY, (unsigned int)w, (unsigned int)h, (unsigned int)c1, (unsigned int)c2);
    }
    else if (str_eq(word, "text"))
    {
        match_char('(');
        int posX = parse_expr();
        match_char(',');
        int posY = parse_expr();
        match_char(',');
        char str_buf[MAX_STR_LEN];
        if (!parse_string_value(str_buf, MAX_STR_LEN))
            str_buf[0] = '\0';
        match_char(',');
        int color = parse_expr();
        int scale = match_char(',') ? parse_expr() : 1;
        match_char(')');
        if (posX >= 0 && posY >= 0 && scale > 0)
            fb_draw_text((unsigned int)posX, (unsigned int)posY, str_buf, (unsigned int)color, (unsigned int)scale);
    }
    else if (str_eq(word, "cls"))
    {
        match_char('(');
        skip_spaces();
        unsigned int color = (*src != ')') ? (unsigned int)parse_expr() : 0x000F172A;
        match_char(')');
        fb_draw_rect(0, 0, 800, 600, color);
    }
    else if (str_eq(word, "wait"))
    {
        match_char('(');
        int ms = parse_expr();
        match_char(')');
        if (ms > 0)
            delay_ms(ms);
    }
    else if (str_eq(word, "print"))
    {
        match_char('(');
        int first = 1;
        while (*src && *src != ')')
        {
            skip_spaces();
            if (!first)
                gui_console_print(" ");
            first = 0;
            char str_buf[MAX_STR_LEN];
            if (parse_string_value(str_buf, MAX_STR_LEN))
                gui_console_print(str_buf);
            else
            {
                char nbuf[16];
                int_to_str(parse_expr(), nbuf);
                gui_console_print(nbuf);
            }
            match_char(',');
        }
        match_char(')');
        gui_console_print("\n");
    }
    else if (str_eq(word, "eval"))
    {
        match_char('(');
        char code_buf[MAX_STR_LEN];
        if (parse_string_value(code_buf, MAX_STR_LEN))
        {
            match_char(')');
            const char *saved_src = src;
            lang_eval(code_buf);
            src = saved_src;
        }
        else
        {
            match_char(')');
        }
    }
    else
    {
        skip_spaces();
        if (match_char('='))
            assign_variable(word);
        else if (match_char('('))
        {
            match_char(')');
            const char *fn_body = get_func(word);
            if (fn_body)
            {
                const char *saved_src = src;
                src = fn_body;
                eval_lua_block(0);
                src = saved_src;
            }
        }
        else
        {
            while (*src && *src != ';' && *src != '\n')
                src++;
        }
    }
}
static void eval_lua_block(int stop_at_else)
{
    while (*src)
    {
        skip_spaces();
        if (*src == '\0')
            return;
        if (stop_at_else && peek_word("else"))
            return;
        if (match_word("end"))
            return;
        eval_statement();
    }
}
void lang_eval(const char *code)
{
    src = code;
    while (*src)
    {
        skip_spaces();
        if (*src == '\0')
            break;
        eval_statement();
    }
}
