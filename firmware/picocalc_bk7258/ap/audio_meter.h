#pragma once
#include <stdint.h>

/* All amplitudes are signed PCM counts, not sound pressure. */
enum { BLOCK = 320, TAKE = 150, SAMPLES = BLOCK * TAKE, WARM = 10 };
typedef struct {
    int dc32, initialized;
    int64_t raw_sum;
    uint64_t energy;
    unsigned peak, clipped, flat, quiet, frames, rms[TAKE], bin[TAKE];
} Meter;

static inline unsigned magnitude(int x)
{
    return x < 0 ? (unsigned)-x : (unsigned)x;
}
static inline unsigned root_u64(uint64_t x)
{
    uint64_t bit = (uint64_t)1 << 62, y = 0;
    while (bit > x)
        bit >>= 2;
    while (bit) {
        if (x >= y + bit) {
            x -= y + bit;
            y = (y >> 1) + bit;
        } else
            y >>= 1;
        bit >>= 2;
    }
    return (unsigned)y;
}

/* Existing BK Pico J9 reference, one 1 kHz period at 16 kHz. */
static const int16_t reference16[] = {0, 3135,  5793,  7568,  8192,  7568,  5793,  3135,
                                      0, -3135, -5793, -7568, -8192, -7568, -5793, -3135};
static inline int edge_scale(int x, unsigned i, unsigned n)
{
    unsigned side = i < n - 1 - i ? i : n - 1 - i;
    return side < 160 ? x * (int)side / 160 : x;
}
static inline int16_t burst_pcm(unsigned i)
{
    return i < 3840 ? (int16_t)edge_scale(reference16[i % 16], i, 3840) : 0;
}

/* Run the DC estimator through warm-up too. Keep each channel independent. */
static inline void meter_block(Meter *m, const int16_t *src, int16_t *dst, int measure)
{
    uint64_t energy = 0;
    int64_t re = 0, im = 0;
    int flat = 1;
    for (unsigned i = 0; i < BLOCK; i++) {
        int x = src[2 * i];
        if (!m->initialized) {
            m->dc32 = 32 * x;
            m->initialized = 1;
        }
        int y = (32 * x - m->dc32) / 32;
        m->dc32 += y;
        if (!measure)
            continue;
        if (x != src[0])
            flat = 0;
        m->raw_sum += x;
        m->clipped += magnitude(x) >= 32760;
        if (y > 32767)
            y = 32767;
        if (y < -32768)
            y = -32768;
        if (dst)
            dst[i] = (int16_t)y;
        if (magnitude(y) > m->peak)
            m->peak = magnitude(y);
        energy += (uint64_t)(y * y);
        re += y * reference16[i % 16];
        im += y * reference16[(i + 4) % 16];
    }
    if (!measure)
        return;
    m->energy += energy;
    m->flat += flat;
    unsigned rms = root_u64(energy / BLOCK);
    m->quiet += rms <= 3;
    m->rms[m->frames] = rms;
    /* Coherent 1 kHz amplitude, independent of the acoustic phase. */
    re /= 8192 * (BLOCK / 2);
    im /= 8192 * (BLOCK / 2);
    m->bin[m->frames++] = root_u64((uint64_t)(re * re + im * im));
}
static inline unsigned percentile(const unsigned *values, unsigned n, unsigned pct)
{
    unsigned a[TAKE];
    if (!n || n > TAKE || pct > 100)
        return 0;
    for (unsigned i = 0; i < n; i++) {
        unsigned j = i;
        while (j && a[j - 1] > values[i]) {
            a[j] = a[j - 1];
            j--;
        }
        a[j] = values[i];
    }
    return a[(n - 1) * pct / 100];
}
static inline unsigned overall(const Meter *m)
{
    return m->frames ? root_u64(m->energy / (BLOCK * m->frames)) : 0;
}
/* Use sustained dynamics, so a single click or a steady hum is less likely
 * to win. A manual channel is always honoured, including a silent one. */
static inline unsigned quality(const Meter *m)
{
    unsigned lo = percentile(m->rms, m->frames, 20), hi = percentile(m->rms, m->frames, 95);
    if (hi < 10 || m->flat == m->frames)
        return 0;
    return (hi - lo) * 256u / (lo + 16) / (1 + m->clipped / 16);
}
static inline unsigned choose_channel(const Meter m[2], unsigned request)
{
    if (request == 1 || request == 2)
        return request - 1;
    unsigned a = quality(m), b = quality(m + 1);
    return a == b ? overall(m + 1) > overall(m) : b > a;
}
static inline unsigned gain_q8(const Meter *m, int raw)
{
    if (raw || !m->peak || !quality(m))
        return 256;
    unsigned floor = percentile(m->rms, m->frames, 20);
    unsigned voice = percentile(m->rms, m->frames, 95);
    /* At PGA 0 we measured P95=18..42 in idle takes. Do not turn that
     * floor into a loud hiss. Limit the floor as well as the peak. */
    if (voice <= 48 || voice < 2 * floor + 16)
        return 256;
    unsigned g = 24000u * 256 / m->peak;
    unsigned ceiling = floor > 5 ? 160u * 256 / floor : 32u * 256;
    if (ceiling < 256)
        ceiling = 256;
    return g > ceiling ? ceiling : g;
}
static inline int16_t monitor_pcm(int sample, unsigned g, unsigned i)
{
    int x = sample * (int)g / 256;
    if (x > 32767)
        x = 32767;
    if (x < -32768)
        x = -32768;
    return (int16_t)edge_scale(x, i, SAMPLES);
}
