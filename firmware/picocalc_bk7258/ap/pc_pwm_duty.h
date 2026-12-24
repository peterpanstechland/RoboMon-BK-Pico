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
