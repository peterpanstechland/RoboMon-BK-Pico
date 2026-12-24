/* Render interleaved SBC PCM as mono 16 kHz without losing fractional
 * phase at packet boundaries. Integer coefficients are normalized Q15
 * Hamming-windowed sinc, 25 taps, 6.4 kHz cutoff at each input rate. */
#pragma once
#include <stdint.h>
#include <string.h>
typedef struct {
    unsigned rate, phase, head;
    int16_t delay[32];
    int previous;
    const int16_t *fir;
} BtPcm;

static const int16_t bt_fir[3][25] = {
    {41, 86, 0, -236, -237, 368, 890, 0, -1904, -1763, 2868, 9736, 13070, 9736, 2868, -1763, -1904, 0, 890, 368, -237, -236, 0, 86, 41},
    {-70, -52, 45, 234, 343, 63, -683, -1362, -975, 1191, 4748, 8135, 9534, 8135, 4748, 1191, -975, -1362, -683, 63, 343, 234, 45, -52, -70},
    {-41, 19, 128, 237, 164, -255, -893, -1191, -417, 1768, 4867, 7629, 8738, 7629, 4867, 1768, -417, -1191, -893, -255, 164, 237, 128, 19, -41}
};
static inline int bt_pcm_init(BtPcm *state, unsigned rate)
{
    memset(state,0,sizeof *state);
    switch(rate) {
    case 16000: break;
    case 32000: state->fir=bt_fir[0]; break;
    case 44100: state->fir=bt_fir[1]; break;
    case 48000: state->fir=bt_fir[2]; break;
    default: return -1;
    }
    state->rate=rate;
    return 0;
}

static inline unsigned bt_pcm_convert(BtPcm *s, const int16_t *src, unsigned count,
                                      unsigned channels, int16_t *out)
{
    if (!s->rate || !src || count>128 || !out || (channels!=1 && channels!=2)) return 0;
    unsigned n=0;
    for (unsigned i=0;i<count;++i) {
        int a=channels==1 ? src[i] : ((int)src[2*i]+src[2*i+1])/2;
        if (!s->fir) { out[n++]=(int16_t)a; continue; }
        s->head=(s->head+1)&31;
        s->delay[s->head]=a;
        int32_t sum=0;
        for (unsigned j=0;j<25;++j) sum+=s->delay[(s->head-j)&31]*(int)s->fir[j];
        int value=sum/32768;
        if (value>32767) value=32767;
        if (value< -32768) value=-32768;
        s->phase+=16000;
        if (s->phase>=s->rate) {
            s->phase-=s->rate;
            out[n++]=(int16_t)(value+(s->previous-value)*(int)s->phase/16000);
        }
        s->previous=value;
    }
    return n;
}
