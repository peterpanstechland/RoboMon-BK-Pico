/* BK7258 differential ADC. RX DMA owns the input ring until stop_rx. */
#include "pc_mic.h"
#include "board.h"
#include <common/bk_include.h>
#include <driver/aud_adc.h>
#include <driver/aud_common.h>
#include <driver/dma.h>
#include <driver/audio_ring_buff.h>
#include "sys_hal.h"
#include "sys_reg.h"
#include "bk_private/bk_general_dma.h"
#include <string.h>

static uint32_t rx[BLOCK * 12 + 2] __attribute__((aligned(64)));
static int16_t pair[2 * BLOCK] __attribute__((aligned(4)));
static dma_id_t id = DMA_ID_MAX;
static RingBufferContext input;
static unsigned pending_pairs, skipped_blocks;
unsigned pc_mic_skipped_blocks(void) { return skipped_blocks; }
unsigned pc_mic_pending_pairs(void) { return pending_pairs; }

void pc_mic_clear(void *ptr, size_t bytes)
{
    volatile unsigned char *p = ptr;
    while (bytes--)
        *p++ = 0;
}

static void stop_rx(void)
{
    if (id >= DMA_ID_MAX)
        return;
    bk_dma_stop(id);
    bk_dma_deinit(id);
    bk_dma_free(DMA_DEV_AUDIO, id);
    id = DMA_ID_MAX;
}

static int start_rx(uint32_t fifo)
{
    dma_config_t cfg = {0};
    if (bk_dma_driver_init() != BK_OK)
        return PC_IO;
    id = bk_dma_alloc(DMA_DEV_AUDIO);
    if (id >= DMA_ID_MAX)
        return PC_IO;
    cfg.mode = DMA_WORK_MODE_REPEAT;
    cfg.chan_prio = 1;
    cfg.src.dev = DMA_DEV_AUDIO_RX;
    cfg.dst.dev = DMA_DEV_DTCM;
    cfg.src.width = cfg.dst.width = DMA_DATA_WIDTH_32BITS;
    cfg.src.addr_inc_en = cfg.dst.addr_inc_en = DMA_ADDR_INC_ENABLE;
    cfg.src.addr_loop_en = cfg.dst.addr_loop_en = DMA_ADDR_LOOP_ENABLE;
    cfg.src.start_addr = fifo;
    cfg.src.end_addr = fifo + 4;
    cfg.dst.start_addr = (uint32_t)rx;
    cfg.dst.end_addr = cfg.dst.start_addr + sizeof rx;
    /* One 20 ms stereo block. A 1024-byte transfer stops short of that block,
     * the reader never runs, and the DMA pause address is never moved. */
    if (bk_dma_init(id, &cfg) != BK_OK || bk_dma_set_transfer_len(id, sizeof pair) != BK_OK)
        return PC_IO;
#if CONFIG_SPE
    if (bk_dma_set_src_sec_attr(id, DMA_ATTR_SEC) != BK_OK ||
        bk_dma_set_dest_sec_attr(id, DMA_ATTR_SEC) != BK_OK)
        return PC_IO;
#endif
    ring_buffer_init(&input, (uint8_t *)rx, sizeof rx, id, RB_DMA_TYPE_WRITE);
    ring_buffer_clear(&input);
    if (bk_dma_start(id) != BK_OK)
        return PC_IO;
    return PC_OK;
}

static int read_block(void)
{
    uint32_t t = pc_now();
    for (;;) {
        unsigned fill = ring_buffer_get_fill_size(&input);
        if (fill >= sizeof(rx) - 8 || bk_dma_get_repeat_wr_pause(id))
            return 10;
        if (fill >= sizeof pair)
            return ring_buffer_read(&input, (uint8_t *)pair, sizeof pair) == sizeof pair ? 0 : 11;
        if (pc_now() - t > 160)
            return 12;
        pc_ms(1);
    }
}

static bool adc_open;

void pc_mic_close(void)
{
    if (adc_open)
        bk_aud_adc_stop();
    stop_rx();
    if (adc_open)
        bk_aud_adc_deinit();
    adc_open = false;
    pc_mic_clear(rx, sizeof rx);
    pc_mic_clear(pair, sizeof pair);
}

int pc_mic_open(void)
{
    if (adc_open || id < DMA_ID_MAX)
        return PC_INVALID;
    pending_pairs = skipped_blocks = 0;
    uint32_t fifo = 0;
    int rc = 0;
    pc_out(RM_AMP, false);
    aud_adc_config_t adc = DEFAULT_AUD_ADC_CONFIG();
    adc.adc_chl = AUD_ADC_CHL_LR;
    adc.adc_mode = AUD_ADC_MODE_DIFFEN;
    adc.samp_rate = 16000;
    adc.adc_gain = 45;
    if (bk_aud_adc_init(&adc) != BK_OK) {
        rc = 1;
        goto done;
    }
    adc_open = true;
    if (bk_aud_adc_set_mic_mode(AUD_MIC_BOTH, AUD_ADC_MODE_DIFFEN) != BK_OK ||
        bk_aud_set_ana_mic0_gain(0) != BK_OK || bk_aud_set_ana_mic1_gain(0) != BK_OK) {
        rc = 4;
        goto done;
    }
    unsigned reg[2] = {sys_hal_get_ana_reg19_value(), sys_hal_get_ana_reg27_value()};
    for (unsigned c = 0; c < 2; c++) {
        if ((reg[c] & (1u << 13)) || !(reg[c] & (1u << 28)) || ((reg[c] >> 15) & 15)) {
            rc = 5;
            goto done;
        }
    }
    pc_ms(200);
    if (bk_aud_adc_get_fifo_addr(&fifo) != BK_OK || start_rx(fifo)) {
        rc = 6;
        goto done;
    }
    if (bk_aud_adc_set_adcl_wr_threshold(8) != BK_OK || bk_aud_adc_start() != BK_OK) {
        rc = 13;
        goto done;
    }
    return 0;
done:
    pc_mic_close();
    return rc;
}

static int poll_block(int16_t *lr, size_t count, bool ordered)
{
    int dropped;
    if (!adc_open || !lr || count < 2 * BLOCK || id >= DMA_ID_MAX)
        return PC_INVALID;
    /* Echo alignment needs a recent block. During live speech upload
     * the contents of the queue are all useful, including after a pause.
     * Reading the oldest block advances the DMA pause address as usual. */
    for (dropped = 0; dropped < 8; dropped++) {
        unsigned fill = ring_buffer_get_fill_size(&input);
        int paused = bk_dma_get_repeat_wr_pause(id);
        if (fill < sizeof pair)
            return paused && !ordered ? PC_IO : 0;
        if (ordered || fill <= sizeof pair * 2 || dropped == 7) {
            /* Stereo samples newer than the block handed to the caller. */
            pending_pairs=(fill-sizeof pair)/sizeof(uint32_t);
            if (ring_buffer_read(&input, (uint8_t *)lr, sizeof pair) != sizeof pair)
                return PC_IO;
            return 1;
        }
        if (ring_buffer_read(&input, (uint8_t *)lr, sizeof pair) != sizeof pair)
            return PC_IO;
        skipped_blocks++;
    }
    return PC_IO;
}

int pc_mic_poll(int16_t *lr, size_t count)
{
    return poll_block(lr, count, false);
}

int pc_mic_poll_ordered(int16_t *lr, size_t count)
{
    return poll_block(lr, count, true);
}

int pc_mic_record(int16_t *clips, size_t samples, Meter m[2], const _Atomic bool *cancel,
                  void (*on_ready)(void))
{
    if (!clips || samples < 2 * SAMPLES || !m || !cancel || adc_open || id < DMA_ID_MAX)
        return PC_INVALID;
    if (*cancel)
        return 14;
    unsigned t = 0, ms = 0;
    int rc = 0;
    memset(m, 0, 2 * sizeof *m);
    rc = pc_mic_open();
    if (rc)
        goto done;
    t = pc_now();
    for (unsigned i = 0; i < WARM + TAKE; i++) {
        if (*cancel) {
            rc = 14;
            goto done;
        }
        if (i == WARM && on_ready)
            on_ready();
        if ((rc = read_block()))
            goto done;
        for (unsigned c = 0; c < 2; c++) {
            int16_t *out = i >= WARM ? clips + c * SAMPLES + (i - WARM) * BLOCK : NULL;
            meter_block(m + c, pair + c, out, i >= WARM);
        }
    }
    ms = pc_now() - t;
    if (ms < 3120 || ms > 3300 || m[0].frames != TAKE || m[1].frames != TAKE)
        rc = 18;
done:
    pc_mic_close();
    if (*cancel)
        rc = 14;
    if (rc) {
        pc_mic_clear(clips, 2 * SAMPLES * sizeof *clips);
        pc_mic_clear(m, 2 * sizeof *m);
    }
    return rc;
}
