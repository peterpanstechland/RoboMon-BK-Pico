#include "audio_meter.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    Meter m[2] = {0};
    int16_t in[2 * BLOCK], out[BLOCK];
    for (unsigned i = 0; i < BLOCK; i++) {
        in[2 * i] = 12100;
        in[2 * i + 1] = -7000;
    }
    for (unsigned c = 0; c < 2; c++) {
        meter_block(m + c, in + c, NULL, 0);
        assert(!m[c].frames && !m[c].peak);
        meter_block(m + c, in + c, out, 1);
        assert(!overall(m + c) && m[c].flat == 1 && m[c].quiet == 1);
        assert(gain_q8(m + c, 0) == 256);
    }
    for (unsigned i = 1; i < TAKE; i++) {
        for (unsigned j = 0; j < BLOCK; j++) {
            in[2 * j] = i == 20 && j == 0 ? -32768 : 12100;
            in[2 * j + 1] = -7000 + (i >= 50 && i < 80 ? reference16[(j + 3) % 16] : 0);
        }
        meter_block(m, in, NULL, 1);
        meter_block(m + 1, in + 1, out, 1);
    }
    assert(m[0].clipped == 1 && m[0].peak == 32768);
    assert(m[1].bin[60] > 8000 && m[1].bin[60] < 8500 && m[1].bin[15] == 0);
    assert(choose_channel(m, 0) == 1 && choose_channel(m, 1) == 0 && choose_channel(m, 2) == 1);
    assert(gain_q8(m + 1, 1) == 256 && gain_q8(m + 1, 0) > 256);
    assert(root_u64(UINT64_C(32768) * 32768 * SAMPLES / SAMPLES) == 32768);
    assert(monitor_pcm(-32768, 8192, 200) == -32768 && monitor_pcm(32767, 8192, 200) == 32767);
    assert(!monitor_pcm(3100, 256, 0) && !monitor_pcm(-3100, 256, SAMPLES - 1));
    assert(!burst_pcm(0) && !burst_pcm(3839) && !burst_pcm(4000) && burst_pcm(164) == 8192);
    memset(m, 0, sizeof m);
    for (unsigned i = 0; i < TAKE; i++) {
        for (unsigned j = 0; j < BLOCK; j++) {
            in[2 * j] = i < 80 ? 0 : ((j & 1) ? -24 : 24);
            in[2 * j + 1] = -in[2 * j];
        }
        meter_block(m, in, NULL, 1);
        meter_block(m + 1, in + 1, NULL, 1);
    }
    assert(overall(m) && overall(m) == overall(m + 1));
    assert(gain_q8(m, 0) == 256 && gain_q8(m + 1, 0) == 256);
    for (unsigned i = 0; i < TAKE; i++)
        m[0].rms[i] = i < 120 ? 9 : 25;
    m[0].peak = 441;
    m[0].flat = 0;
    assert(gain_q8(m, 0) == 256);
    for (unsigned i = 0; i < TAKE; i++)
        m[0].rms[i] = i < 120 ? 10 : 200;
    assert(gain_q8(m, 0) == 16 * 256);
    for (unsigned i = 0; i < 120; i++)
        m[0].rms[i] = 4;
    assert(gain_q8(m, 0) == 32 * 256);
    puts(
        "PASS dual ADC / DC / clip / flat / isolated click / 1 kHz / opposite phase / gain / fade");
    return 0;
}
