#include "topbar.h"
#include "clock.h"
#include "../fs/fat32.h"
#include "stdio.h"
#include "string.h"
#include "keyboard.h"

//File made on Dec 17th of 2026
//config lives in /TOPBAR.CONF

extern const unsigned SCREEN_WIDTH;
extern uint8_t* g_ScreenBuffer;
void putchr(int x, int y, char c);
void putcolor(int x, int y, uint8_t color);

static topbar_config_t g_cfg;
static int g_topbar_active = 0;
static int g_last_second = -1;

static inline uint64_t topbar_rdtsc(void){
    uint32_t lo, hi;
    __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
    return ((uint64_t)hi << 32) | lo;
}

static void topbar_defaults(void){
    memset(&g_cfg, 0, sizeof(g_cfg));
    g_cfg.enabled = 1;
    g_cfg.show_time = 1;
    g_cfg.show_date = 1;
    g_cfg.show_os_name = 1;
    g_cfg.show_cpu_insn = 1;
    g_cfg.use_24h = 1;
    g_cfg.bar_color = TOPBAR_COLOR;
    g_cfg.text_color = TOPBAR_COLOR;
    g_cfg.utc_offset = 0;
    strcpy(g_cfg.os_name, "AphelionOS");
}

static int parse_int(const char* s){
    int val = 0;
    int sign = 1;
    if(*s == '-'){
        sign = -1;
        s++;
    }
    while(*s >= '0' && *s <= '9'){
        val = val * 10 + (*s - '0');
        s++;
    }
    return val * sign;
}

static char* topbar_append(char* dst, const char* src){
    while(*src){
        *dst++ = *src++;
    }
    *dst = '\0';
    return dst;
}

static char* topbar_append_int(char* dst, int v){
    char tmp[16];
    int ti = 0;
    if(v < 0){
        *dst++ = '-';
        v = -v;
    }
    if(v == 0){
        tmp[ti++] = '0';
    } else {
        while(v > 0){
            tmp[ti++] = (char)('0' + (v % 10));
            v /= 10;
        }
    }
    while(ti > 0){
        *dst++ = tmp[--ti];
    }
    *dst = '\0';
    return dst;
}

static char* topbar_append_uint64(char* dst, uint64_t v){
    char tmp[24];
    int ti = 0;
    if(v == 0){
        tmp[ti++] = '0';
    } else {
        while(v > 0){
            tmp[ti++] = (char)('0' + (v % 10));
            v /= 10;
        }
    }
    while(ti > 0){
        *dst++ = tmp[--ti];
    }
    *dst = '\0';
    return dst;
}

static int topbar_save_config(void){
    char buf[512];
    char* p = buf;

    p = topbar_append(p, "# topbar config\n");
    p = topbar_append(p, "# edit from inside the os with: topbar set <key> <val>\n");
    p = topbar_append(p, "# reboot to apply. yes, really.\n");
    p = topbar_append(p, "# If setting text color does not work try setting bar color first.\n");

    p = topbar_append(p, "enabled=");
    p = topbar_append_int(p, g_cfg.enabled);
    p = topbar_append(p, "\n");

    p = topbar_append(p, "show_time=");
    p = topbar_append_int(p, g_cfg.show_time);
    p = topbar_append(p, "\n");

    p = topbar_append(p, "show_date=");
    p = topbar_append_int(p, g_cfg.show_date);
    p = topbar_append(p, "\n");

    p = topbar_append(p, "show_os_name=");
    p = topbar_append_int(p, g_cfg.show_os_name);
    p = topbar_append(p, "\n");

    p = topbar_append(p, "show_cpu_insn=");
    p = topbar_append_int(p, g_cfg.show_cpu_insn);
    p = topbar_append(p, "\n");

    p = topbar_append(p, "use_24h=");
    p = topbar_append_int(p, g_cfg.use_24h);
    p = topbar_append(p, "\n");

    p = topbar_append(p, "bar_color=");
    p = topbar_append_int(p, g_cfg.bar_color);
    p = topbar_append(p, "\n");

    p = topbar_append(p, "text_color=");
    p = topbar_append_int(p, g_cfg.text_color);
    p = topbar_append(p, "\n");

    p = topbar_append(p, "utc_offset=");
    p = topbar_append_int(p, g_cfg.utc_offset);
    p = topbar_append(p, "\n");

    p = topbar_append(p, "os_name=");
    p = topbar_append(p, g_cfg.os_name);
    p = topbar_append(p, "\n");

    size_t len = (size_t)(p - buf);

    if(fat32_write_file(g_get_fs(), TOPBAR_CONF_PATH, buf, len) != 0){
        return -1;
    }
    return 0;
}

void topbar_load_config(void){
    topbar_defaults();

    if(!fat32_current_path()){
        return;
    }

    char buf[512];
    size_t rd = 0;
    if(fat32_read_file(g_get_fs(), TOPBAR_CONF_PATH, buf, sizeof(buf), &rd) != 0){
        return;
    }

    char* p = buf;
    while(*p){
        char* line_start = p;
        while(*p && *p != '\n' && *p != '\r'){
            p++;
        }
        char saved = *p;
        *p = '\0';

        char* q = line_start;
        while(*q == ' ' || *q == '\t'){
            q++;
        }
        if(*q != '#' && *q != '\0'){
            char* eq = q;
            while(*eq && *eq != '='){
                eq++;
            }
            if(*eq == '='){
                *eq = '\0';
                char* key = q;
                char* val = eq + 1;
                char* ke = key + strlen(key);
                while(ke > key && (ke[-1] == ' ' || ke[-1] == '\t')){
                    ke--;
                }
                *ke = '\0';
                while(*val == ' ' || *val == '\t'){
                    val++;
                }

                if(strcmp(key, "enabled") == 0){
                    g_cfg.enabled = parse_int(val);
                }
                else if(strcmp(key, "show_time") == 0){
                    g_cfg.show_time = parse_int(val);
                }
                else if(strcmp(key, "show_date") == 0){
                    g_cfg.show_date = parse_int(val);
                }
                else if(strcmp(key, "show_os_name") == 0){
                    g_cfg.show_os_name = parse_int(val);
                }
                else if(strcmp(key, "show_cpu_insn") == 0){
                    g_cfg.show_cpu_insn = parse_int(val);
                }
                else if(strcmp(key, "use_24h") == 0){
                    g_cfg.use_24h = parse_int(val);
                }
                else if(strcmp(key, "bar_color") == 0){
                    g_cfg.bar_color = parse_int(val);
                }
                else if(strcmp(key, "text_color") == 0){
                    g_cfg.text_color = parse_int(val);
                }
                else if(strcmp(key, "utc_offset") == 0){
                    g_cfg.utc_offset = parse_int(val);
                    clock_set_offset(g_cfg.utc_offset);
                }
                else if(strcmp(key, "os_name") == 0){
                    size_t i = 0;
                    while(val[i] && val[i] != '\r' && val[i] != '\n' && i < sizeof(g_cfg.os_name) - 1){
                        g_cfg.os_name[i] = val[i];
                        i++;
                    }
                    g_cfg.os_name[i] = '\0';
                }
            }
        }

        if(saved == '\0'){
            break;
        }
        p++;
        if(saved == '\r' && *p == '\n'){
            p++;
        }
    }

    clock_set_24h(g_cfg.use_24h);
    clock_set_offset(g_cfg.utc_offset);
}

void topbar_init(void){
    topbar_defaults();
    topbar_load_config();
    g_topbar_active = 1;
    topbar_draw();
}

void topbar_shutdown(void){
    g_topbar_active = 0;
}

int topbar_is_enabled(void){
    return g_topbar_active && g_cfg.enabled;
}

topbar_config_t* topbar_get_config(void){
    return &g_cfg;
}

static int topbar_put_str(int x, int y, const char* s, uint8_t attr){
    int cx = x;
    while(*s && cx < (int)SCREEN_WIDTH){
        putchr(cx, y, *s);
        putcolor(cx, y, attr);
        cx++;
        s++;
    }
    return cx;
}

static int topbar_put_str_right(const char* s, int y, uint8_t attr){
    int len = (int)strlen(s);
    int x = (int)SCREEN_WIDTH - len - 1;
    if(x < 0){
        x = 0;
    }
    topbar_put_str(x, y, s, attr);
    return x;
}

static int topbar_fmt_time(char* out, int hour, int minute, int is_pm){
    int i = 0;
    out[i++] = (char)('0' + (hour / 10) % 10);
    out[i++] = (char)('0' + hour % 10);
    out[i++] = ':';
    out[i++] = (char)('0' + (minute / 10) % 10);
    out[i++] = (char)('0' + minute % 10);
    if(!g_cfg.use_24h){
        out[i++] = ' ';
        out[i++] = is_pm ? 'p' : 'a';
        out[i++] = 'm';
    }
    out[i] = '\0';
    return i;
}

static int topbar_fmt_date(char* out, int year, int month, int day){
    int i = 0;
    out[i++] = (char)('0' + (year / 1000) % 10);
    out[i++] = (char)('0' + (year / 100) % 10);
    out[i++] = (char)('0' + (year / 10) % 10);
    out[i++] = (char)('0' + year % 10);
    out[i++] = '/';
    out[i++] = (char)('0' + (month / 10) % 10);
    out[i++] = (char)('0' + month % 10);
    out[i++] = '/';
    out[i++] = (char)('0' + (day / 10) % 10);
    out[i++] = (char)('0' + day % 10);
    out[i] = '\0';
    return i;
}

void topbar_draw(void){
    if(!topbar_is_enabled()){
        return;
    }

    uint8_t attr = (uint8_t)g_cfg.bar_color;
    int y = TOPBAR_ROW;

    for(unsigned x = 0; x < SCREEN_WIDTH; x++){
        putchr((int)x, y, ' ');
        putcolor((int)x, y, attr);
    }

    if(g_cfg.show_os_name){
        topbar_put_str(1, y, g_cfg.os_name, attr);
    }

    if(g_cfg.show_cpu_insn){
        uint64_t tsc = topbar_rdtsc();
        char cbuf[32];
        char* cp = cbuf;
        cp = topbar_append(cp, "TSC:");
        cp = topbar_append_uint64(cp, tsc);
        int oslen = g_cfg.show_os_name ? (int)strlen(g_cfg.os_name) : 0;
        int cx = 2 + oslen;
        if(cx > 0 && cx < 160){
            topbar_put_str(cx, y, cbuf, attr);
        }
    }

    if(g_cfg.show_date){
        int yr, mo, d;
        clock_get_date(&yr, &mo, &d);
        char dbuf[16];
        topbar_fmt_date(dbuf, yr, mo, d);
        int dlen = (int)strlen(dbuf);
        int dx = (int)SCREEN_WIDTH / 2 - dlen / 2;
        topbar_put_str(dx, y, dbuf, attr);
    }

    if(g_cfg.show_time){
        int h, m, s, pm;
        clock_get_time(&h, &m, &s, &pm);
        char tbuf[16];
        topbar_fmt_time(tbuf, h, m, pm);
        topbar_put_str_right(tbuf, y, attr);
    }
}

void topbar_redraw(void){
    if(!topbar_is_enabled()){
        return;
    }
    int h, m, s, pm;
    clock_get_time(&h, &m, &s, &pm);
    if(s != g_last_second){
        g_last_second = s;
        topbar_draw();
    }
}

void cmd_topbar(const char* args){
    const char* p = args ? args : "";
    while(*p == ' '){
        p++;
    }

    if(*p == '\0'){
        printf("enabled=%u show_time=%u show_date=%u show_os_name=%u show_cpu_insn=%u 24h=%u\n",
               (unsigned)g_cfg.enabled, (unsigned)g_cfg.show_time, (unsigned)g_cfg.show_date,
               (unsigned)g_cfg.show_os_name, (unsigned)g_cfg.show_cpu_insn, (unsigned)g_cfg.use_24h);
        printf("bar_color=%u text_color=%u utc_offset=%d os_name=%s\n",
               (unsigned)g_cfg.bar_color, (unsigned)g_cfg.text_color, g_cfg.utc_offset, g_cfg.os_name);
        printf("conf file: %s\n", TOPBAR_CONF_PATH);
        return;
    }

    char cmd[16];
    int ci = 0;
    while(*p && *p != ' ' && ci < 15){
        cmd[ci++] = *p++;
    }
    cmd[ci] = '\0';
    while(*p == ' '){
        p++;
    }

    if(strcmp(cmd, "reload") == 0){
        topbar_load_config();
        topbar_draw();
        printf("topbar config reloaded from %s.\n", TOPBAR_CONF_PATH);
        return;
    }
    if(strcmp(cmd, "draw") == 0){
        topbar_draw();
        printf("topbar redrawn.\n");
        return;
    }
    if(strcmp(cmd, "save") == 0){
        if(topbar_save_config() != 0){
            printf("failed to write %s\n", TOPBAR_CONF_PATH);
            return;
        }
        printf("wrote %s\n", TOPBAR_CONF_PATH);
        return;
    }
    if(strcmp(cmd, "set") == 0){
        char key[32];
        int ki = 0;
        while(*p && *p != ' ' && ki < 31){
            key[ki++] = *p++;
        }
        key[ki] = '\0';
        while(*p == ' '){
            p++;
        }
        if(*p == '\0'){
            printf("usage: topbar set <key> <value>\n");
            return;
        }
        char val[32];
        int vi = 0;
        while(*p && vi < 31){
            val[vi++] = *p++;
        }
        val[vi] = '\0';

        if(strcmp(key, "enabled") == 0){
            g_cfg.enabled = parse_int(val);
        } else if(strcmp(key, "show_time") == 0){
            g_cfg.show_time = parse_int(val);
        } else if(strcmp(key, "show_date") == 0){
            g_cfg.show_date = parse_int(val);
        } else if(strcmp(key, "show_os_name") == 0){
            g_cfg.show_os_name = parse_int(val);
        } else if(strcmp(key, "show_cpu_insn") == 0){
            g_cfg.show_cpu_insn = parse_int(val);
        } else if(strcmp(key, "use_24h") == 0){
            g_cfg.use_24h = parse_int(val);
            clock_set_24h(g_cfg.use_24h);
        } else if(strcmp(key, "bar_color") == 0){
            g_cfg.bar_color = parse_int(val);
        } else if(strcmp(key, "text_color") == 0){
            g_cfg.text_color = parse_int(val);
        } else if(strcmp(key, "utc_offset") == 0){
            g_cfg.utc_offset = parse_int(val);
            clock_set_offset(g_cfg.utc_offset);
        } else if(strcmp(key, "os_name") == 0){
            strcpy(g_cfg.os_name, val);
        } else {
            printf("unknown key: %s\n", key);
            return;
        }

        if(topbar_save_config() != 0){
            printf("set ok but failed to write %s\n", TOPBAR_CONF_PATH);
            return;
        }
        topbar_draw();
        printf("ok. wrote %s. you may need to reboot to apply.\n", TOPBAR_CONF_PATH);
        return;
    }

    printf("usage: topbar [reload|draw|save|set <key> <val>]\n");
}