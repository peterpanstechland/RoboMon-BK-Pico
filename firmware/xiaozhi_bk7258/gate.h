#pragma once
/* Barge-in timings count 20 ms ADC frames. Listening still uses `threshold`
 * on its own. Mode 1 is the host-test gate: 160 ms grace, then 4 speech
 * frames at the listen threshold. Echo is rejected before this runs. */
typedef struct { unsigned age, run, active, tail, votes, confirmed; } Gate;
static _Atomic int barge_mode = 1;
static inline void barge_set(int mode)
{
    if (mode < 0) mode = 0;
    if (mode > 3) mode = 3;
    barge_mode = mode;
}
static inline int barge_get(void) { return barge_mode; }
static inline int interrupt_voice(Gate *g, int speech, unsigned level, unsigned threshold)
{
    if (barge_mode == 3) return 0;
    unsigned grace = barge_mode == 0 ? 4 : barge_mode == 2 ? 15 : 8;
    unsigned need = barge_mode == 0 ? 2 : barge_mode == 2 ? 12 : 4;
    unsigned mult = barge_mode == 2 ? 3 : 1;
    if (g->age < grace) { g->age++; return 0; }
    g->run = speech && level >= threshold * mult ? g->run + 1 : 0;
    return g->run >= need;
}

/* During loud speech, require votes from both acoustic paths. Short gaps
 * remain guarded against the tail of a syllable. With no reference the
 * ordinary low-volume and pause gates remain available. */
static inline int interrupt_reply(Gate *g,int local,unsigned level,unsigned threshold,
                                  unsigned volume,unsigned reference,unsigned evidence)
{
    int mode=barge_get();
    if (mode==3) return 0;
    if (reference>=128) {
        g->active=1;
        g->tail=mode==2?12:8;
    }
    if (g->active && g->tail && volume) {
        /* Standard requires five votes in seven frames, strict seven
         * strong votes in nine. Only count a current positive frame. */
        unsigned vote=mode==2?evidence>=2:evidence!=0;
        unsigned window=mode==0?4:mode==1?7:9;
        unsigned need=mode==0?3:mode==1?5:7;
        g->votes=((g->votes<<1)|vote)&((1u<<window)-1);
        if (vote && (unsigned)__builtin_popcount(g->votes)>=need) {
            g->confirmed=(unsigned)__builtin_popcount(g->votes);
            return 1;
        }
    } else g->votes=0;
    if (!mode || volume<=12) return interrupt_voice(g,local,level,threshold);
    if (g->tail || !g->active) {
        if (g->tail && reference<128) --g->tail;
        g->run=0;
        return 0;
    }
    unsigned mult=mode==2?3:1;
    unsigned need=mode==2?12:6;
    g->run=local && level>=threshold*mult?g->run+1:0;
    return g->run>=need;
}
