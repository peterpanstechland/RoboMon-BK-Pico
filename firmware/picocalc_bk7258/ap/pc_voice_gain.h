#pragma once
#include "audio_meter.h"

enum { VOICE_KNEE = 20480, VOICE_LIMIT = 29696, VOICE_RMS = 6800 };
/* One gain per 3 s channel. Estimate active voice from many 20 ms windows,
 * so a single mechanical tick cannot suppress the rest of the clip. */
static inline unsigned voice_gain_q8(const Meter *m)
{
    unsigned hi = percentile(m->rms, m->frames, 95);
    unsigned lo = percentile(m->rms, m->frames, 10);
    if (!hi || !m->peak || m->flat == m->frames)
        return 256;
    unsigned q = VOICE_RMS * 256u / hi;
    unsigned max_gain = 256 * 256;
    if (hi < 16 || hi < lo + lo / 2 + 4)
        max_gain = 256;
    else if (lo && hi / lo < 6) {
        max_gain = 1600u * 256 / lo;
        if (max_gain < 256)
            max_gain = 256;
        if (max_gain > 256 * 256)
            max_gain = 256 * 256;
    }
    return q > max_gain ? max_gain : q;
}
/* Linear below the knee. A rational curve rounds loud transients without
 * a sudden flat top. Gain is bounded so even -32768 * 65536 fits int32. */
static inline int16_t voice_pcm(int16_t sample, unsigned q, unsigned i)
{
    int x = (int)sample * (int)q / 256;
    unsigned a = magnitude(x);
    if (a > VOICE_KNEE) {
        unsigned width = VOICE_LIMIT - VOICE_KNEE;
        a = VOICE_LIMIT - width * width / (a - VOICE_KNEE + width);
    }
    return (int16_t)edge_scale(x < 0 ? -(int)a : (int)a, i, SAMPLES);
}

/* Profiles 2/3 work on buffered speech before playback. Correct the
 * spectral balance first, then ride the gain across neighbouring frames.
 * No input-gain changes. Only the current channel is processed in place. */
static inline unsigned speech_shape(int16_t *clip, const Meter *m, unsigned profile)
{
    unsigned env[TAKE], gain[TAKE];
    if (profile == 1) {
        unsigned q = voice_gain_q8(m);
        for (unsigned k = 0; k < TAKE; k++)
            gain[k] = q;
    } else {
        /* High pass at ~155 Hz, mild presence shelf near 1 kHz. Both
         * states use fixed point so quiet audio retains its resolution. */
        int32_t bass = (int)clip[0] * 256, mid = 0;
        for (unsigned k = 0; k < TAKE; k++) {
            uint64_t sum = 0;
            for (unsigned j = 0; j < BLOCK; j++) {
                unsigned i = k * BLOCK + j;
                int hp = (int)clip[i] * 256 - bass;
                bass += hp / 16;
                mid += (hp - mid) / 3;
                int x = (hp + (hp - mid) * 3 / 4) / 256;
                if (x > 32767)
                    x = 32767;
                if (x < -32768)
                    x = -32768;
                clip[i] = (int16_t)x;
                sum += (uint64_t)(x * x);
            }
            env[k] = root_u64(sum / BLOCK);
        }
        unsigned hi = percentile(env, TAKE, 95), lo = percentile(env, TAKE, 10);
        unsigned target = profile == 3 ? 21000 : 14200;
        /* Permit continuous speech. Never let estimated room noise alone
         * veto the entire take, or let silence switch to maximum gain. */
        unsigned gate = lo * 2 + 4;
        if (gate > hi / 6)
            gate = hi / 6;
        if (gate < 14)
            gate = 14;
        unsigned hold = hi / 5;
        if (hold < 32)
            hold = 32;
        for (unsigned k = 0; k < TAKE; k++) {
            unsigned left = k < 2 ? 0 : k - 2, right = k + 2 < TAKE ? k + 2 : TAKE - 1;
            uint64_t sum = 0;
            for (unsigned t = left; t <= right; t++)
                sum += (uint64_t)env[t] * env[t];
            unsigned local = root_u64(sum / (right - left + 1));
            unsigned denom = local > hold ? local : hold;
            unsigned q = target * 256u / denom;
            if (q > 256u * 256)
                q = 256u * 256;
            if (hi < 28 || (hi < 65 && hi < lo + lo / 2 + 5))
                q = 256;
            if (local < gate)
                q = (q * local / gate) * local / gate;
            if (env[k] < gate && q > 256)
                q = 256 + (q - 256) * env[k] / gate;
            gain[k] = q;
        }
    }
    uint64_t energy = 0;
    for (unsigned k = 0; k < TAKE; k++) {
        int a = (int)gain[k ? k - 1 : k], b = (int)gain[k], c = (int)gain[k + 1 < TAKE ? k + 1 : k];
        for (unsigned j = 0; j < BLOCK; j++) {
            int q = j < BLOCK / 2 ? b + (a - b) * (BLOCK / 2 - (int)j) / BLOCK
                                  : b + (c - b) * ((int)j - BLOCK / 2) / BLOCK;
            unsigned i = k * BLOCK + j;
            int y = voice_pcm(clip[i], (unsigned)q, i);
            clip[i] = (int16_t)y;
            energy += (uint64_t)(y * y);
        }
    }
    return root_u64(energy / SAMPLES);
}
