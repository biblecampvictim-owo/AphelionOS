#include "clock.h"
#include <stdint.h>

//File made on December 18th, 2026

static uint64_t g_start_tsc = 0;
static uint32_t g_base_seconds = 12 * 3600; //start at 12:00:00 on 2026-01-01
static uint32_t g_base_days = 0; //days since 2026-01-01 from rtc
static int g_use_24h = 1;
static int g_utc_offset = 0; //hours offset

//tweak this!
#define TSC_CYCLES_PER_SEC 3750000000ULL

extern uint8_t inb(uint16_t port);
extern void outb(uint16_t port, uint8_t val);

static inline uint64_t rdtsc(void){
    uint32_t lo, hi;
    __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
    return ((uint64_t)hi << 32) | lo;
}

static uint8_t cmos_read(uint8_t reg){
    outb(0x70, reg);
    return inb(0x71);
}

static int cmos_updating(void){
    return (cmos_read(0x0A) & 0x80) != 0;
}

static uint8_t bcd_to_bin(uint8_t v){
    return (uint8_t)((v & 0x0F) + ((v >> 4) * 10));
}

static int is_leap(int y){
    return (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0));
}

static uint32_t days_since_2026(int y, int m, int d){
    static const int mdays[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
    int32_t days = 0;

    if(y >= 2026){
        for(int i = 2026; i < y; i++){
            days += is_leap(i) ? 366 : 365;
        }
    } else {
        for(int i = y; i < 2026; i++){
            days -= is_leap(i) ? 366 : 365;
        }
    }

    for(int i = 1; i < m; i++){
        days += mdays[i - 1];
        if(i == 2 && is_leap(y)){
            days += 1;
        }
    }

    days += (d - 1);
    if(days < 0){
        days = 0;
    }
    return (uint32_t)days;
}

static void clock_read_rtc(void){
    while(cmos_updating()){}

    uint8_t sec  = cmos_read(0x00);
    uint8_t min  = cmos_read(0x02);
    uint8_t hour = cmos_read(0x04);
    uint8_t day  = cmos_read(0x07);
    uint8_t mon  = cmos_read(0x08);
    uint8_t yr   = cmos_read(0x09);
    uint8_t regb = cmos_read(0x0B);

    while(cmos_updating()){}

    if(!(regb & 0x04)){
        sec  = bcd_to_bin(sec);
        min  = bcd_to_bin(min);
        hour = (uint8_t)(bcd_to_bin(hour & 0x7F) | (hour & 0x80));
        day  = bcd_to_bin(day);
        mon  = bcd_to_bin(mon);
        yr   = bcd_to_bin(yr);
    }

    if(!(regb & 0x02) && (hour & 0x80)){
        hour = (uint8_t)(((hour & 0x7F) + 12) % 24);
    }
    hour &= 0x7F;

    int full_year = 2000 + (int)yr;

    g_base_seconds = (uint32_t)hour * 3600U + (uint32_t)min * 60U + (uint32_t)sec;
    g_base_days = days_since_2026(full_year, (int)mon, (int)day);
    g_start_tsc = rdtsc();
}

void clock_init(void){
    g_use_24h = 1;
    g_utc_offset = 0;
    clock_read_rtc();
}

void clock_tick(void){
    //rdtsc does the ticking now, nothing to count here
}

void clock_update(void){
    //rdtsc still does the ticking. What did u expect?
}

static uint32_t clock_elapsed_seconds(void){
    uint64_t now = rdtsc();
    if(now < g_start_tsc){
        return 0;
    }
    uint64_t diff = now - g_start_tsc;
    return (uint32_t)(diff / TSC_CYCLES_PER_SEC);
}

//total seconds since 2026-01-01 00:00:00, including utc_offset
static int64_t clock_total_seconds(void){
    int64_t total = ((int64_t)g_base_days * 86400LL)
                  + (int64_t)g_base_seconds
                  + (int64_t)clock_elapsed_seconds()
                  + ((int64_t)g_utc_offset * 3600);
    return total;
}

void clock_get_time(int* hour, int* minute, int* second, int* is_pm){
    int64_t total = clock_total_seconds();

    //wrap into 0..86399 for time of day, even if offset is negative
    int64_t tod = total % 86400;
    if(tod < 0){
        tod += 86400;
    }
    uint32_t u = (uint32_t)tod;

    uint32_t h = u / 3600;
    uint32_t m = (u % 3600) / 60;
    uint32_t s = u % 60;

    int pm = (h >= 12) ? 1 : 0;

    if(!g_use_24h){
        if(h == 0){
            h = 12;
        } else if(h > 12){
            h -= 12;
        }
    }

    if(hour){ *hour = (int)h; }
    if(minute){ *minute = (int)m; }
    if(second){ *second = (int)s; }
    if(is_pm){ *is_pm = pm; }
}

void clock_get_date(int* year, int* month, int* day){
    int64_t total = clock_total_seconds();
    int64_t days = total / 86400;
    if(days < 0){
        days = 0;
    }

    int y = 2026;
    int m = 1;
    int d = 1 + (int)days;

    static const int mdays[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
    while(d > mdays[m - 1] + ((m == 2 && is_leap(y)) ? 1 : 0)){
        d -= mdays[m - 1] + ((m == 2 && is_leap(y)) ? 1 : 0);
        m++;
        if(m > 12){
            m = 1;
            y++;
        }
    }

    if(year){ *year = y; }
    if(month){ *month = m; }
    if(day){ *day = d; }
}

void clock_set_24h(int use_24h){
    g_use_24h = use_24h ? 1 : 0;
}

int clock_get_24h(void){
    return g_use_24h;
}

void clock_set_offset(int offset_hours){
    g_utc_offset = offset_hours;
}

int clock_get_offset(void){
    return g_utc_offset;
}