#pragma once
#include <stdint.h>
/* Slow release, fast attack. Never amplify the echo detector or train the
 * background estimate while the loudspeaker is active. Q8 gain, up to 8x. */
typedef struct { unsigned floor, gain; } SpeechLevel;
static inline unsigned voice_floor(SpeechLevel *s, unsigned level)
{
    if (!s->floor) s->floor = 24;
    if (level < s->floor) s->floor = (s->floor*3 + level)/4;
    else if (level < s->floor*2 + 16) s->floor = (s->floor*31 + level + 15)/32;
    if (s->floor < 10) s->floor = 10;
    return s->floor;
}
static inline unsigned normalize_speech(SpeechLevel *s, int16_t *pcm, unsigned count,
                                        unsigned level)
{
    unsigned desired = 256;
    if (level > s->floor*2 + 24) {
        desired = 2400u*256u/level;
        if (desired > 2048) desired = 2048;
        if (desired < 256) desired = 256;
    }
    if (s->gain < 256) s->gain = 256;
    unsigned first = s->gain;
    s->gain = desired < first ? desired : (first*2 + desired)/3;
    uint32_t sum = 0;
    for (unsigned i=0; i<count; ++i) {
        int gain = (int)first + ((int)s->gain - (int)first)*(int)(i+1)/(int)count;
        int x = (int)pcm[i]*gain/256;
        int a = x < 0 ? -x : x;
        if (a > 24576) a = 30720 - 6144*6144/(a-18432);
        pcm[i]=(int16_t)(x < 0 ? -a : a);
        sum += (unsigned)a;
    }
    return sum/count;
}
