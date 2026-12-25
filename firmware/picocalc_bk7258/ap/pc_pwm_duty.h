#pragma once
#include <stdint.h>
enum {
    SPK_HZ = 16000,
    SPK_PERIOD = 650,
    SPK_CENTER = SPK_PERIOD / 2,
    SPK_MIN = 2,
    SPK_CURVE = 1025,
    SPK_RAMP = 1600,
    SPK_QUANTUM = 26000000 / SPK_HZ
};
/* Clock from the 26 MHz crystal. PWM runs at 40 kHz. Start and end
 * near zero bias. The coupling capacitors see a 64 ms smooth transition and 36 ms of zero PCM.
 * Standard BK PWM mode starts low, so the compare is period - high. */
static inline uint16_t pc_compare(const int16_t *pcm, unsigned n, unsigned i, unsigned level)
{
    if (i < SPK_RAMP || i >= SPK_RAMP + n) {
        unsigned k = i < SPK_RAMP ? i : n + 2 * SPK_RAMP - 1 - i;
        if (k >= SPK_CURVE)
            return SPK_CENTER;
        /* Smoothstep, zero slope at both ends. k ranges from 0 to 1024. */
        uint64_t shape = (uint64_t)k * k * (3072 - 2 * k);
        unsigned bias = (unsigned)((shape * (SPK_CENTER - SPK_MIN) + (1ull << 29)) >> 30);
        return SPK_PERIOD - SPK_MIN - bias;
    }
    int x = pcm[i - SPK_RAMP];
    x = x > 29696 ? 29696 : x < -29696 ? -29696 : x;
    /* Level 1..4 corresponds to 1/4..1 of limited PCM range. */
    int v = x * (int)level * SPK_CENTER;
    return SPK_CENTER - (v + (v < 0 ? -65536 : 65536)) / 131072;
}

static inline uint16_t pc_live_compare(int16_t sample, unsigned volume)
{
    int x = sample;
    x = x > 29696 ? 29696 : x < -29696 ? -29696 : x;
    int v = x * (int)volume * SPK_CENTER;
    return SPK_CENTER - (v + (v < 0 ? -409600 : 409600)) / 819200;
}

/* The streaming IRQ alone updates this state. Hold over sub-millisecond
 * scheduling jitter. On a cut, or after 2 ms without new samples, ease back
 * to zero PCM in 4 ms. The shutdown bias ramp has its own final parking duty. */
typedef struct { unsigned idle, origin; } PcStreamTail;
/* Optional foreground probe. The IRQ scales PCM about the zero-bias
 * duty, including samples already queued. Only the IRQ owns remaining.
 * A stopped worker cannot leave the output attenuated. */
enum { PC_DUCK_IN=128, PC_DUCK_HOLD=3200, PC_DUCK_OUT=768,
       PC_DUCK_TOTAL=PC_DUCK_IN+PC_DUCK_HOLD+PC_DUCK_OUT };
static inline unsigned pc_duck_duty(unsigned duty,unsigned remaining)
{
    if (!remaining || remaining>PC_DUCK_TOTAL) return duty;
    unsigned depth=240;
    if (remaining>PC_DUCK_TOTAL-PC_DUCK_IN)
        depth=(PC_DUCK_TOTAL-remaining)*240u/PC_DUCK_IN;
    else if (remaining<PC_DUCK_OUT)
        depth=remaining*240u/PC_DUCK_OUT;
    return (duty*(256u-depth)+SPK_CENTER*depth+128u)>>8;
}

enum { SPK_GAP=32, SPK_FADE=64 };
static inline unsigned pc_idle_duty(PcStreamTail *tail, unsigned last,
                                    unsigned cut, unsigned parking)
{
    if (parking) return last;
    if (cut || !tail->idle) {
        tail->origin=last;
        tail->idle=cut?SPK_GAP:0;
    }
    if (tail->idle<SPK_GAP+SPK_FADE) ++tail->idle;
    if (tail->idle<=SPK_GAP) return last;
    unsigned k=tail->idle-SPK_GAP;
    /* Smoothstep in Q18. All intermediates fit a signed 32-bit value. */
    unsigned w=k*k*(3*SPK_FADE-2*k);
    return (tail->origin*(262144u-w)+SPK_CENTER*w+131072u)>>18;
}
