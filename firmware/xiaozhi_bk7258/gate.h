#pragma once
/* Barge-in timings count 20 ms ADC frames. Listening still uses `threshold`
 * on its own. Mode 1 is the host-test gate: 160 ms grace, then 4 speech
 * frames at the listen threshold. Echo is rejected before this runs. */
typedef struct { unsigned age, run; } Gate;
static int barge_mode = 1;
static inline void barge_set(int mode)
{
    if (mode < 0) mode = 0;
    if (mode > 2) mode = 2;
    barge_mode = mode;
}
static inline int barge_get(void) { return barge_mode; }
static inline int interrupt_voice(Gate *g, int speech, unsigned level, unsigned threshold)
{
    unsigned grace = barge_mode == 0 ? 4 : barge_mode == 2 ? 15 : 8;
    unsigned need = barge_mode == 0 ? 2 : barge_mode == 2 ? 12 : 4;
    unsigned mult = barge_mode == 2 ? 3 : 1;
    if (g->age < grace) { g->age++; return 0; }
    g->run = speech && level >= threshold * mult ? g->run + 1 : 0;
    return g->run >= need;
}
