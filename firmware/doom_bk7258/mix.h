#pragma once
#include <stdint.h>
void mix_init(void);
void mix_play(const char *name);
void mix_map(int level);
int mix_one(int mode);
unsigned mix_events(void);
typedef struct {
    int from, to;
    unsigned phase, tone, samples, nonzero;
} mix_rate;
void mix_output(mix_rate *st, int mode, int16_t *out, unsigned count);
