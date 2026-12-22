#pragma once
#include "picocalc.h"

/* Start at the first tic and stop after the final completed frame. Elapsed
 * includes all non-display work (logic, rendering, I/O and scheduling). */
typedef struct {
    uint64_t start_us, wall_us, lcd_us, slowest_us;
    uint32_t frames, gametics;
    int error;
    bool display, running;
} pc_profile;
void pc_profile_start(pc_profile *p,bool display);
int pc_profile_frame(pc_profile *p,const uint8_t *pixels,size_t n,const uint8_t *rgb,size_t colors);
int pc_profile_finish(pc_profile *p,uint32_t gametics);
unsigned pc_profile_rate100(uint32_t count,uint64_t us);
int pc_lcd_benchmark(pc_profile *p);
