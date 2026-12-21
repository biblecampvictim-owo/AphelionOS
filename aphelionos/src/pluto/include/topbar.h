#ifndef TOPBAR_H
#define TOPBAR_H

#include <stdint.h>

//made on Dec 17, 2026
//config lives in /TOPBAR.CONF

#define TOPBAR_ROW        0
#define TOPBAR_HEIGHT     1
#define TOPBAR_COLOR      0x1F
#define TOPBAR_ACCENT     0x4F

#define TOPBAR_CONF_PATH  "TOPBAR.CONF"

typedef struct {
    int enabled;
    int show_time;
    int show_date;
    int show_os_name;
    int show_cpu_insn;
    int use_24h;
    int bar_color;
    int text_color;
    char os_name[32];
    int utc_offset;
} topbar_config_t;

void topbar_init(void);
void topbar_load_config(void);
void topbar_draw(void);
void topbar_redraw(void);
void topbar_shutdown(void);

int  topbar_is_enabled(void);
topbar_config_t* topbar_get_config(void);
void cmd_topbar(const char* args);

#endif