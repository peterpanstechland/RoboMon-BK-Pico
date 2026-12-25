/* Output-only, 16 kHz mono. No delay line, no allocation or ISR work.
 * Each live decoder owns one envelope. Reset at stream boundaries. */
#pragma once
#include <stdint.h>

enum { PLAY_KNEE=21504, PLAY_MAX=29696, PLAY_UNITY=256, PLAY_SLICE=64 };
enum PlaySource { PLAY_REPLY, PLAY_PHONE, PLAY_CLIP };
typedef struct { unsigned peak, gain; } PlayGain;

static inline unsigned play_abs(int x) { return (unsigned)(x<0?-x:x); }

/* Leave the low half of the digital range alone. The cap decreases as
 * recent peaks increase. Never normalize quiet gaps to full scale. */
static inline unsigned play_target(unsigned peak, unsigned volume, enum PlaySource src)
{
    if (volume<=12 || peak<=48) return PLAY_UNITY;
    unsigned top=src==PLAY_REPLY?1024:src==PLAY_PHONE?768:448;
    if (src!=PLAY_CLIP) {
        unsigned cap=(src==PLAY_REPLY?40000u:35000u)*PLAY_UNITY/peak;
        if (cap<PLAY_UNITY) return PLAY_UNITY;
        if (top>cap) top=cap;
    }
    unsigned step=volume>25?13:volume-12;
    unsigned extra=(top-PLAY_UNITY)*step*step/169;
    if (peak<256) extra=extra*(peak-48)/208;
    return PLAY_UNITY+extra;
}

/* Preserve the dry peak if it already reaches the speaker driver's ceiling.
 * The rounded shoulder has slope 1 at the knee and keeps PWM headroom. */
static inline int16_t play_shape(int16_t sample,unsigned gain)
{
    if (gain==PLAY_UNITY) return sample;
    unsigned dry=play_abs(sample);
    unsigned a=(dry*gain+128)/PLAY_UNITY;
    if (a>PLAY_KNEE) {
        const unsigned span=PLAY_MAX-PLAY_KNEE;
        a=PLAY_MAX-span*span/(span+a-PLAY_KNEE);
        if (a<dry) a=dry>PLAY_MAX?PLAY_MAX:dry;
    }
    return (int16_t)(sample<0?-(int)a:(int)a);
}

/* Look at up to 4 ms already in the decoder buffer. Follow a peak
 * immediately and let it decay over ~300 ms. Ramp gain within each slice
 * to keep adjacent packets continuous. src and dst may be identical. */
static inline void play_block(PlayGain *s,enum PlaySource path,unsigned volume,
                              const int16_t *src,int16_t *dst,unsigned count)
{
    while (count) {
        unsigned n=count>PLAY_SLICE?PLAY_SLICE:count;
        s->peak-=(s->peak*n+4799)/4800;
        for (unsigned j=0;j<n;j++) {
            unsigned a=play_abs(src[j]);
            if (a>s->peak) s->peak=a;
        }
        unsigned goal=play_target(s->peak,volume,path);
        unsigned start=s->gain?s->gain:PLAY_UNITY;
        if (volume<=12) start=PLAY_UNITY;
        unsigned end=goal;
        if (goal>start) end=start+((goal-start)*n+511)/512;
        for (unsigned j=0;j<n;j++) {
            int g=(int)start+((int)end-(int)start)*(int)(j+1)/(int)n;
            dst[j]=play_shape(src[j],(unsigned)g);
        }
        s->gain=end;
        src+=n;
        dst+=n;
        count-=n;
    }
}

/* Matched left, right and both reference tones. Only increase the
 * sine's amplitude. Do not run it through a speech compressor. */
static inline int16_t play_tone(int16_t original,unsigned volume)
{
    unsigned step=volume>25?13:volume>12?volume-12:0;
    return (int16_t)((int)original*(24576+(int)step*5120/13)/24576);
}
