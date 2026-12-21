#ifndef CLOCK_H
#define CLOCK_H

#include <stdint.h>

void clock_init(void);
void clock_tick(void);
void clock_update(void);

void clock_get_time(int* hour, int* minute, int* second, int* is_pm);
void clock_get_date(int* year, int* month, int* day);

void clock_set_24h(int use_24h);
int  clock_get_24h(void);

void clock_set_offset(int offset_hours);
int  clock_get_offset(void);

#endif