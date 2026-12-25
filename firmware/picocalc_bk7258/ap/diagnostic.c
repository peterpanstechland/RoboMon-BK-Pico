/* Synchronous board test. The PicoCalc worker owns both DMA streams.
 * No network, codecs, flash, AEC, AGC or live mic-to-speaker feedback. */
#include "board.h"
#include <common/bk_include.h>
#include <driver/aud_adc.h>
#include <driver/aud_common.h>
#include "audio_hw.h"
#include "audio_meter.h"
#include "sys_hal.h"
#include "bk_private/bk_general_dma.h"
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

static uint32_t rx[2560 + 2] __attribute__((aligned(64)));
static RingBufferContext input;
static dma_id_t adc_dma = DMA_ID_MAX;
static Meter meters[2];
static int16_t stereo[BLOCK * 2], mono[BLOCK];
static _Atomic bool cancel;
static unsigned adc = 45, pga, mirror;
static unsigned high_water, empty;
static const int16_t zeros[BLOCK];

void rm_cancel(void)
{
    cancel = true;
}
void rm_settings(char *s, size_t n)
{
    snprintf(s, n, "VOL %u ADC %u PGA %u SYNC %u", rm_get_volume(), adc, pga, mirror);
}
int rm_config(char op, unsigned v)
{
    switch (op) {
    case 'v':
        if (v > 25)
            return PC_INVALID;
        rm_volume(v);
        break;
    case 'g':
        if (v > 63)
            return PC_INVALID;
        adc = v;
        break;
    case 'p':
        if (v > 15)
            return PC_INVALID;
        pga = v;
        break;
    case 'y':
        if (v > 1)
            return PC_INVALID;
        mirror = v;
        break;
    default:
        return PC_INVALID;
    }
    return PC_OK;
}
static void wipe(void *buf, size_t n)
{
    volatile uint8_t *p = buf;
    while (n--)
        *p++ = 0;
}
static void close_input(void)
{
    bk_aud_adc_stop();
    rm_dma_close(false, &adc_dma);
    bk_aud_adc_deinit();
    wipe(rx, sizeof rx);
    wipe(stereo, sizeof stereo);
}
static int open_input(void)
{
    aud_adc_config_t cfg = DEFAULT_AUD_ADC_CONFIG();
    cfg.adc_chl = AUD_ADC_CHL_LR;
    cfg.adc_mode = AUD_ADC_MODE_DIFFEN;
    cfg.samp_rate = 16000;
    cfg.adc_gain = adc;
    uint32_t fifo;
    if (bk_aud_adc_init(&cfg) != BK_OK)
        return PC_IO;
    if (bk_aud_adc_set_mic_mode(AUD_MIC_BOTH, AUD_ADC_MODE_DIFFEN) ||
        bk_aud_set_ana_mic0_gain(pga) || bk_aud_set_ana_mic1_gain(pga))
        goto fail;
    /* Same optional mirror as the BK7258 SDK dual-mic ATE path.
     * Use HAL accessors only on the pinned EVT target. */
    unsigned a = sys_hal_get_ana_reg19_value(), b = sys_hal_get_ana_reg27_value();
    if (mirror)
        sys_hal_set_ana_reg27_value(a);
    unsigned effective = sys_hal_get_ana_reg27_value();
    char s[100];
    snprintf(s, sizeof s, "ANA / REG19 %08X REG27 %08X EFFECTIVE %08X", a, b, effective);
    pc_log(s);
    if (mirror && a != effective)
        goto fail;
    pc_ms(160);
    if (bk_aud_adc_get_fifo_addr(&fifo) != BK_OK ||
        rm_dma_open(false, fifo, &adc_dma, &input, rx, sizeof rx))
        goto fail;
    return PC_OK;
fail:
    close_input();
    return PC_IO;
}
static int read_block(void)
{
    uint32_t t = pc_now();
    for (;;) {
        unsigned bytes = ring_buffer_get_fill_size(&input);
        if (bytes > high_water)
            high_water = bytes;
        if (bytes >= sizeof(rx) - 8 || bk_dma_get_repeat_wr_pause(adc_dma)) {
            pc_log("RX / FULL OR PAUSED");
            return PC_IO;
        }
        if (bytes >= sizeof stereo)
            return ring_buffer_read(&input, (uint8_t *)stereo, sizeof stereo) == sizeof stereo
                       ? PC_OK
                       : PC_IO;
        if (pc_now() - t >= 120)
            return PC_TIMEOUT;
        pc_ms(1);
    }
}
static bool aborted(unsigned i)
{
    if (i % 10 == 9) {
        pc_key key = {0};
        if (!pc_keyboard_read(&key) && key.state == PC_DOWN && key.code == 0xb1)
            cancel = true;
    }
    return cancel;
}
static void describe(unsigned ch, bool probe)
{
    Meter *m = meters + ch;
    char s[148];
    snprintf(s, sizeof s, "CH%u / RMS %u PK %u DC %d CLIP %u FLAT %u QUIET %u P20 %u P95 %u",
             ch + 1, overall(m), m->peak, (int)(m->raw_sum / SAMPLES), m->clipped, m->flat,
             m->quiet, percentile(m->rms, TAKE, 20), percentile(m->rms, TAKE, 95));
    pc_log(s);
    if (probe) {
        /* Both bursts use the same phase-independent estimator. The median
         * ignores edge ramps and short impulses in a single block. */
        snprintf(s, sizeof s, "BIN%u / OFF %u A %u B %u AFTER %u", ch + 1,
                 percentile(m->bin + 10, 25, 50), percentile(m->bin + 48, 6, 50),
                 percentile(m->bin + 78, 6, 50), percentile(m->bin + 110, 25, 50));
        pc_log(s);
    }
}
static int feed(unsigned index, bool probe)
{
    /* RX leads the queued TX by about 4 blocks. */
    if (!rm_queued())
        empty++;
    if (!probe || index < 40 || (index >= 52 && index < 70) || index >= 82)
        return rm_send(zeros, BLOCK);
    unsigned start = (index - (index < 70 ? 40 : 70)) * BLOCK;
    for (unsigned j = 0; j < BLOCK; j++)
        mono[j] = burst_pcm(start + j);
    return rm_send(mono, BLOCK);
}
static int replay(int16_t *clip, unsigned ch, bool raw)
{
    char s[100];
    unsigned gain = gain_q8(&meters[ch], raw);
    snprintf(s, sizeof s, "PLAY / CH%u GAIN_Q8 %u VOL %u", ch + 1, gain, rm_get_volume());
    pc_log(s);
    rm_progress(ch ? "PLAY 2" : "PLAY 1", 0, 0, 0);
    int rc = rm_start_padded();
    if (rc)
        return rc;
    unsigned t = pc_now(), sent = 0;
    for (unsigned i = 0; i < TAKE && !rc; i++) {
        if (aborted(i))
            break;
        if (!rm_queued())
            empty++;
        for (unsigned j = 0; j < BLOCK; j++)
            mono[j] = monitor_pcm(clip[sent + j], gain, sent + j);
        rc = rm_send(mono, BLOCK);
        if (!rc)
            sent += BLOCK;
    }
    if (!rc && !cancel) {
        rc = rm_send(zeros, BLOCK);
        if (!rc)
            rc = rm_drain();
    }
    unsigned elapsed = pc_now() - t;
    rm_stream_stop();
    snprintf(s, sizeof s, "PLAY / FRAMES %u MS %u PEAK %u EMPTY %u", sent, elapsed, rm_peak(),
             empty);
    pc_log(s);
    if (!cancel && (sent != SAMPLES || elapsed < 2950 || elapsed > 3180 || empty))
        return PC_TIMEOUT;
    return rc;
}
int rm_diagnostic(char op, char *result, size_t n)
{
    bool probe = op == 'k', tx = probe || op == 'z';
    bool record = op == 'r' || op == '1' || op == '2' || op == 'u' || op == 'i';
    bool raw = op == 'u' || op == 'i';
    unsigned wanted = (op == '1' || op == 'u') ? 1 : (op == '2' || op == 'i') ? 2 : 0;
    int16_t *clips = NULL;
    char s[120];
    int rc = PC_IO;
    bool opened = false, started = false;
    cancel = false;
    high_water = empty = 0;
    memset(meters, 0, sizeof meters);
    if (record) {
        clips = pc_frame_alloc(2 * SAMPLES * sizeof(*clips));
        if (!clips) {
            pc_log("REC / NO PSRAM");
            return PC_IO;
        }
    }
    const char *phase = probe ? "PROBE" : tx ? "ZERO" : record ? "REC" : "LEVEL";
    rm_settings(s, sizeof s);
    pc_log(s);
    pc_log(phase);
    rm_progress(phase, 0, 0, 0);
    pc_out(RM_AMP, false);
    if (open_input())
        goto done;
    opened = true;
    if (tx) {
        if (rm_start_padded())
            goto done;
        started = true;
        for (unsigned i = 0; i < 3; i++)
            if (rm_send(zeros, BLOCK))
                goto done;
    }
    if (bk_aud_adc_start() != BK_OK)
        goto done;
    unsigned t = pc_now();
    for (unsigned i = 0; i < WARM + TAKE; i++) {
        if ((rc = read_block()) != PC_OK)
            goto done;
        if (tx && (rc = feed(i < WARM ? 0 : i - WARM, probe)) != PC_OK)
            goto done;
        for (unsigned ch = 0; ch < 2; ch++) {
            int16_t *dst = clips && i >= WARM ? clips + ch * SAMPLES + (i - WARM) * BLOCK : NULL;
            meter_block(&meters[ch], stereo + ch, dst, i >= WARM);
        }
        if (i >= WARM && i % 25 == 24 && i + 1 < WARM + TAKE) {
            unsigned j = i - WARM;
            unsigned a = meters[0].rms[j], b = meters[1].rms[j];
            snprintf(s, sizeof s, "LEVEL / FRAME %u RMS %u %u", j + 1, a, b);
            pc_log(s);
            rm_progress(phase, j + 1, a, b);
        }
        if (aborted(i))
            goto done;
    }
    unsigned ms = pc_now() - t;
    if (started) {
        rc = rm_drain();
        rm_stream_stop();
        started = false;
        snprintf(s, sizeof s, "TX / PEAK %u EMPTY %u", rm_peak(), empty);
        pc_log(s);
    }
    close_input();
    opened = false;
    snprintf(s, sizeof s, "RX / FRAMES %u MS %u HIGH %u", meters[0].frames, ms, high_water / 4);
    pc_log(s);
    describe(0, probe);
    describe(1, probe);
    if (rc || ms < 3120 || ms > 3300 || empty) {
        rc = PC_TIMEOUT;
        goto done;
    }
    unsigned ch = choose_channel(meters, wanted);
    if (record)
        rc = replay(clips + ch * SAMPLES, ch, raw);
    unsigned a = overall(meters), b = overall(meters + 1);
    const char *state = meters[0].clipped || meters[1].clipped         ? "CLIP"
                        : !a || !b || meters[0].flat || meters[1].flat ? "CHECK"
                        : a > 8 * b || b > 8 * a                       ? "IMBAL"
                                                                       : "RMS";
    if (probe) {
        unsigned x = percentile(meters[0].bin + 48, 6, 50),
                 y = percentile(meters[1].bin + 48, 6, 50);
        snprintf(result, n, "1K %u / %u %s", x, y,
                 meters[0].clipped || meters[1].clipped ? "CLIP"
                 : (!x && !y)                           ? "LOW"
                 : (x > 8 * y || y > 8 * x)             ? "IMBAL"
                                                        : "");
    } else if (record) {
        snprintf(result, n, "PLAY%u %u / %u %s", ch + 1, a, b, state);
    } else
        snprintf(result, n, "%s %u / %u", state, a, b);
done:
    if (opened)
        close_input();
    if (started)
        rm_stream_stop();
    if (clips) {
        wipe(clips, 2 * SAMPLES * sizeof(*clips));
        pc_frame_free(clips);
    }
    wipe(mono, sizeof mono);
    wipe(meters, sizeof meters);
    if (cancel && !rc) {
        snprintf(result, n, "CANCELLED");
        return PC_OK;
    }
    return rc;
}
