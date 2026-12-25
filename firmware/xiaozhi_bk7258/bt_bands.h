/* Display-only eight-band analyzer. The decoder owns the filter history.
 * No samples are queued for the display. One word holds all eight levels. */
#pragma once
#include <stdint.h>

unsigned bt_spectrum(void);
unsigned bt_depth(void);
int bt_adjustment(void);

typedef struct {
    int32_t x1,x2,y1[8],y2[8];
    unsigned sum[8],level[8],samples;
} BtBands;

static inline unsigned bt_bands_update(BtBands *s,const int16_t *pcm,unsigned n,
                                       unsigned packed)
{
    /* Constant-Q bandpasses at 94, 172, 312, 562, 1000, 1780, 3150,
     * 5500 Hz after resampling to 16 kHz. Coefficients in Q16 are
     * [a, 2*cos(w), a-1]/(1+a), a=sin(w)/(2*1.65). State is Q6. */
    static const int32_t c[8][3]={
        {    725,  129534,  -64086},
        {   1314,  128152,  -62909},
        {   2340,  125444,  -60855},
        {   4077,  119937,  -57382},
        {   6810,  108511,  -51916},
        {  10694,   83962,  -44149},
        {  14587,   33385,  -36362},
        {  13189,  -58165,  -39157},
    };
    static const unsigned step[15]={22,36,55,84,127,194,295,448,682,1037,
                                    1576,2396,3642,5536,8416};
    while (n--) {
        int32_t x=(int32_t)*pcm++ * 64;
        for (int k=0;k<8;k++) {
            int64_t v=(int64_t)c[k][0]*(x-s->x2)+(int64_t)c[k][1]*s->y1[k]
                      +(int64_t)c[k][2]*s->y2[k];
            int32_t y=(int32_t)(v/65536);
            s->y2[k]=s->y1[k];
            s->y1[k]=y;
            s->sum[k]+=(unsigned)(y<0?-y:y);
        }
        s->x2=s->x1;
        s->x1=x;
        /* Attack within 32 ms. Release one step at a time. */
        if (++s->samples<512) continue;
        s->samples=packed=0;
        for (unsigned k=0;k<8;k++) {
            unsigned avg=s->sum[k]>>15;
            s->sum[k]=0;
            unsigned level=0;
            while (level<15 && avg>=step[level]) level++;
            if (level<s->level[k]) level=s->level[k]-1;
            s->level[k]=level;
            packed|=level<<(4*k);
        }
    }
    return packed;
}
