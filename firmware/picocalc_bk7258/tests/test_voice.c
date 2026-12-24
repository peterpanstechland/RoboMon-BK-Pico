#include "pc_voice_gain.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    Meter m = {.frames = TAKE};
    assert(voice_gain_q8(&m) == 256);
    for (unsigned i = 0; i < TAKE; i++)
        m.rms[i] = 5;
    m.peak = 25;
    assert(voice_gain_q8(&m) == 256);
    for (unsigned i = 20; i < TAKE - 20; i++)
        m.rms[i] = 500;
    m.peak = 2300;
    unsigned q = voice_gain_q8(&m);
    assert(q == VOICE_RMS * 256u / 500);
    m.rms[42] = 6000;
    m.peak = 32768;
    assert(voice_gain_q8(&m) == q);
    assert(voice_pcm(32767, q, 0) == 0 && voice_pcm(-32768, q, SAMPLES - 1) == 0);
    for (unsigned k = 1; k <= 65536; k *= 2) {
        int last = -VOICE_LIMIT;
        for (int i = -32768; i <= 32767; i++) {
            int v = voice_pcm(i, k, 1000);
            assert(v >= last && v <= VOICE_LIMIT);
            if (i > -32768)
                assert(v == -voice_pcm(-i, k, 1000));
            last = v;
        }
    }
    static int16_t clip[SAMPLES];
    Meter ref = {.frames = TAKE};
    for (int mode = 0; mode < 3; mode++) {
        unsigned prev = 0;
        for (unsigned g = 1; g <= 3; g++) {
            for (unsigned k = 0; k < TAKE; k++) {
                unsigned amp = mode == 0   ? 222
                               : mode == 1 ? (k < 30 || k >= 120 ? 4
                                              : k % 16 < 6       ? 110
                                                                 : 340)
                                           : 4;
                ref.rms[k] = amp;
                if (amp * 2 > ref.peak)
                    ref.peak = amp * 2;
                for (int j = 0; j < BLOCK; j++)
                    clip[k * BLOCK + j] = reference16[j % 16] * (int)amp / 5793;
            }
            unsigned out = speech_shape(clip, &ref, g);
            printf("case %d profile %u RMS %u\n", mode, g, out);
            if (mode != 2 && g > 1) {
                assert(out > prev && out > 7200);
            }
            if (mode == 2 && g > 1)
                assert(out <= 16);
            prev = out;
            for (unsigned j = 0; j < SAMPLES; j++)
                assert(magnitude(clip[j]) <= VOICE_LIMIT);
        }
    }
    for (unsigned i = 0; i < SAMPLES; i++)
        clip[i] = (i % 2) ? -32768 : 32767;
    assert(speech_shape(clip, &ref, 3) <= VOICE_LIMIT);
    puts("PASS voice: silence, constant noise, click immunity, signed limiter, edge fades");
}
