/* Speech capture with no far-end audio. The two mics on the Pico have
 * different acoustic paths. Choose one per turn instead of summing them
 * or applying the playback echo suppressor to unaccompanied speech. */
#pragma once
#include <stdint.h>

typedef struct {
    unsigned frames, chosen, strength[2], gain, floor, peak, limited;
} NearInput;

static inline void near_start(NearInput *s)
{
    *s=(NearInput){.gain=1024,.floor=22};
}

/* Prefer the first mic when both are usable. Avoid switching channels
 * inside words. Ignore startup transients when selecting the channel. */
static inline unsigned near_select(NearInput *s, unsigned a, unsigned b)
{
    ++s->frames;
    if (s->frames>2 && s->frames<=8) {
        s->strength[0]+=a;
        s->strength[1]+=b;
        if (s->strength[1]>s->strength[0]*3/2+12) s->chosen=1;
        else if (s->strength[0]>s->strength[1]*3/2+12) s->chosen=0;
    }
    return s->chosen;
}

/* Slow gain recovery preserves soft consonants. No noise gate or
 * zeroing. The activity decision only affects when to submit the turn. */
static inline int near_condition(NearInput *s, int16_t *p, unsigned n, unsigned *level)
{
    unsigned sum=0, peak=0;
    for (unsigned i=0;i<n;i++) {
        unsigned a=p[i]<0?-(int)p[i]:p[i];
        if (a>peak) peak=a;
        sum+=a;
    }
    unsigned mag=sum/n;
    if (peak>s->peak) s->peak=peak;
    if (mag<s->floor) s->floor=(s->floor*3+mag)/4;
    else if (mag<s->floor*2+12) s->floor=(s->floor*63+mag+32)/64;
    if (s->floor<6) s->floor=6;
    if (s->floor>150) s->floor=150;
    unsigned target=12*256;
    if (mag && target>2200u*256/mag) target=2200u*256/mag;
    if (peak && target>26000u*256/peak) target=26000u*256/peak;
    if (target<256) target=256;
    unsigned first=s->gain;
    s->gain=target<first?target:(first*7+target)/8;
    sum=0;
    for (unsigned i=0;i<n;i++) {
        int gain=(int)first+((int)s->gain-(int)first)*(int)(i+1)/(int)n;
        int x=(int)p[i]*gain/256;
        unsigned a=x<0?-x:x;
        if (a>24576) {
            a=30720-6144u*6144u/(a-18432);
            s->limited++;
        }
        p[i]=(int16_t)(x<0?-(int)a:(int)a);
        sum+=a;
    }
    *level=sum/n;
    return s->frames>3 && mag>s->floor*2+14 && *level>170;
}
