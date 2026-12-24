/* EVT R1: no I2S RX. GPIO8 is the LCD's D/C. Never call the four-pin mapper. */
#include "board.h"
#include <common/bk_include.h>
#include <driver/aud_adc.h>
#include <driver/dma.h>
#include <driver/i2s.h>
#include <driver/gpio.h>
#include "gpio_driver.h"
#include <driver/audio_ring_buff.h>
#include <stdio.h>
#include <string.h>
#include <stdatomic.h>

enum { MIC_FRAMES=2048, PLAY_FRAMES=4608 };
static union {
    uint32_t out[PLAY_FRAMES+2];
    uint32_t in[MIC_FRAMES+2];
} dma_buf __attribute__((aligned(64)));
static RingBufferContext ring;
/* 0–25 is about 0–62% of full scale. /100 was too quiet, and /64 was
 * still too quiet. The reset during playback was the VAD setjmp overflow,
 * not this gain. Do not exceed 25. */
#define VOLUME_DIV 40
static _Atomic unsigned volume=25;
static _Atomic unsigned pcm_peak;
unsigned rm_peak(void) { return atomic_exchange(&pcm_peak,0); }
static dma_id_t channel=DMA_ID_MAX;
static bool playing;
static void trace_dma(const char *what)
{
    char line[92];
    snprintf(line,sizeof line,"%s DMA %u EN %u LEFT %u FILL %u",what,(unsigned)channel,
        (unsigned)bk_dma_get_enable_status(channel),(unsigned)bk_dma_get_remain_len(channel),
        (unsigned)ring_buffer_get_fill_size(&ring));
    pc_log(line);
}
static void release_dma(bool tx)
{
    if (channel>=DMA_ID_MAX) return;
    bk_dma_stop(channel);
    bk_dma_deinit(channel);
    bk_dma_free(tx?DMA_DEV_I2S:DMA_DEV_AUDIO,channel);
    channel=DMA_ID_MAX;
}
static int start_dma(bool tx,uint32_t fifo)
{
    dma_config_t cfg={0};
    if (bk_dma_driver_init()!=BK_OK) return PC_IO;
    channel=bk_dma_alloc(tx?DMA_DEV_I2S:DMA_DEV_AUDIO);
    if (channel>=DMA_ID_MAX) return PC_IO;
    cfg.mode=DMA_WORK_MODE_REPEAT;
    cfg.chan_prio=1;
    cfg.src.dev=tx?DMA_DEV_DTCM:DMA_DEV_AUDIO_RX;
    cfg.dst.dev=tx?DMA_DEV_I2S:DMA_DEV_DTCM;
    cfg.src.width=cfg.dst.width=DMA_DATA_WIDTH_32BITS;
    cfg.src.addr_inc_en=cfg.dst.addr_inc_en=DMA_ADDR_INC_ENABLE;
    cfg.src.addr_loop_en=cfg.dst.addr_loop_en=DMA_ADDR_LOOP_ENABLE;
    cfg.src.start_addr=tx?(uint32_t)dma_buf.out:fifo;
    cfg.src.end_addr=cfg.src.start_addr+(tx?sizeof(dma_buf.out):4);
    cfg.dst.start_addr=tx?fifo:(uint32_t)dma_buf.in;
    cfg.dst.end_addr=cfg.dst.start_addr+(tx?4:sizeof(dma_buf.in));
    ring_buffer_init(&ring,(uint8_t *)&dma_buf,tx?sizeof(dma_buf.out):sizeof(dma_buf.in),
                     channel,tx?RB_DMA_TYPE_READ:RB_DMA_TYPE_WRITE);
    if (bk_dma_init(channel,&cfg)!=BK_OK || bk_dma_set_transfer_len(channel,1024)!=BK_OK ||
#if CONFIG_SPE
        /* Match the SDK audio drivers' DMA attributes in the SPE build. */
        bk_dma_set_src_sec_attr(channel,DMA_ATTR_SEC)!=BK_OK ||
        bk_dma_set_dest_sec_attr(channel,DMA_ATTR_SEC)!=BK_OK ||
#endif
        bk_dma_start(channel)!=BK_OK) {
        release_dma(tx);
        return PC_IO;
    }
    return PC_OK;
}
int rm_mic(unsigned peaks[2])
{
    if (!peaks || playing || channel<DMA_ID_MAX) return PC_INVALID;
    peaks[0]=peaks[1]=0;
    aud_adc_config_t cfg=DEFAULT_AUD_ADC_CONFIG();
    cfg.adc_chl=AUD_ADC_CHL_LR;
    cfg.adc_mode=AUD_ADC_MODE_DIFFEN;
    cfg.samp_rate=16000;
    cfg.adc_gain=0x2d;
    if (bk_aud_adc_init(&cfg)!=BK_OK) return PC_IO;
    /* The ADC driver does not apply adc_mode in its init function. */
    if (bk_aud_adc_set_mic_mode(AUD_MIC_BOTH,AUD_ADC_MODE_DIFFEN)!=BK_OK) {
        bk_aud_adc_deinit(); return PC_IO;
    }
    pc_ms(160);
    int e=PC_IO;
    uint32_t fifo;
    if (bk_aud_adc_get_fifo_addr(&fifo)==BK_OK && !start_dma(false,fifo) &&
        bk_aud_adc_start()==BK_OK) {
        uint32_t t=pc_now();
        while (ring_buffer_get_fill_size(&ring)<4*MIC_FRAMES && pc_now()-t<350) pc_ms(2);
        unsigned fill=ring_buffer_get_fill_size(&ring);
        e=(fill>=4*MIC_FRAMES && fill<=sizeof(dma_buf.in))?PC_OK:PC_TIMEOUT;
        if (e) trace_dma("MIC");
    }
    bk_aud_adc_stop();
    release_dma(false);
    bk_aud_adc_deinit();

    if (!e) {
        /* Peak-to-peak rejects DC offset. Ignore the first 32 ms of settling. */
        for (unsigned ch=0;ch<2;ch++) {
            int lo=32767,hi=-32768;
            for (unsigned i=512;i<MIC_FRAMES;i++) {
                int x=(int16_t)(dma_buf.in[i]>>(ch*16));
                if (x<lo) lo=x;
                if (x>hi) hi=x;
            }
            peaks[ch]=(unsigned)(hi-lo);
        }
    }
    memset(dma_buf.in,0,sizeof(dma_buf.in));
    return e;
}
void rm_volume(unsigned percent) { if (percent<=25) atomic_store(&volume,percent); }
void rm_stream_stop(void)
{
    if (!playing) return;
    pc_out(RM_AMP,false);
    pc_ms(3);
    release_dma(true);
    bk_i2s_stop();
    bk_i2s_deinit();
    bk_i2s_driver_deinit();
    gpio_dev_unmap(GPIO_6); gpio_dev_unmap(GPIO_7); gpio_dev_unmap(GPIO_9);
    playing=false;
}
int rm_stream_start(unsigned rate)
{
    if (playing || channel<DMA_ID_MAX) return PC_INVALID;
    i2s_config_t cfg=DEFAULT_I2S_CONFIG();
    /* Each 32-bit DMA transfer carries one signed 16-bit sample per side. */
    cfg.store_mode=I2S_LRCOM_STORE_16R16L;
    switch (rate) {
    case 16000: cfg.samp_rate=I2S_SAMP_RATE_16000; break;
    case 32000: cfg.samp_rate=I2S_SAMP_RATE_32000; break;
    case 44100: cfg.samp_rate=I2S_SAMP_RATE_44100; break;
    case 48000: cfg.samp_rate=I2S_SAMP_RATE_48000; break;
    default: return PC_INVALID;
    }
    pc_out(RM_AMP,false);
    memset(dma_buf.out,0,sizeof(dma_buf.out));
    if (bk_i2s_driver_init()!=BK_OK) return PC_IO;
    if (bk_i2s_init_without_gpio(I2S_GPIO_GROUP_0,&cfg)!=BK_OK) {
        bk_i2s_driver_deinit();
        return PC_IO;
    }
    playing=true;
    uint32_t fifo;
    if (gpio_dev_map((gpio_id_t)RM_BCLK,GPIO_DEV_I2S1_CLK)!=BK_OK ||
        gpio_dev_map((gpio_id_t)RM_LRCK,GPIO_DEV_I2S1_SYNC)!=BK_OK ||
        gpio_dev_map((gpio_id_t)RM_DOUT,GPIO_DEV_I2S1_DOUT)!=BK_OK ||
        bk_i2s_get_data_addr(I2S_CHANNEL_1,&fifo)!=BK_OK ||
        /* In Philips mode the SDK primes both unused parallel FIFOs here.
         * Enabling the block alone leaves channel 1 stalled after 39 frames. */
        bk_i2s_start()!=BK_OK || start_dma(true,fifo)) {
        rm_stream_stop(); return PC_IO;
    }
    pc_ms(8);
    pc_out(RM_AMP,true);
    if (!bk_gpio_get_output((gpio_id_t)RM_AMP)) {
        pc_log("I2S / AMP LATCH LOW"); rm_stream_stop(); return PC_IO;
    }
    pcm_peak=0;
    return PC_OK;
}
unsigned rm_stream_push(const int16_t *src,unsigned count,unsigned channels)
{
    if (!playing || !src || (channels!=1 && channels!=2)) return 0;
    uint32_t pairs[128];
    if (count>128 || ring_buffer_get_fill_size(&ring)+4*count>PLAY_FRAMES*4) return 0;
    int g=(int)volume;
    unsigned peak=0;
    for (unsigned i=0;i<count;i++) {
        int val=channels==1?src[i]:((int)src[2*i]+src[2*i+1])/2;
        val=val*g/VOLUME_DIV;
        unsigned amp=val<0?-val:val;
        if (amp>peak) peak=amp;
        pairs[i]=(uint32_t)(uint16_t)val*0x10001u;
    }
    if (peak>pcm_peak) pcm_peak=peak;
    return ring_buffer_write(&ring,(uint8_t *)pairs,4*count)/4;
}
int rm_tone(void)
{
    static const int16_t sine[]={0,3135,5793,7568,8192,7568,5793,3135,
                                0,-3135,-5793,-7568,-8192,-7568,-5793,-3135};
    int e=rm_stream_start(16000);
    if (e) return e;
    for (unsigned burst=0;burst<2 && !e;burst++) {
        unsigned written=0;
        uint32_t t=pc_now();
        for (unsigned i=0;i<240;i++) written+=rm_stream_push(sine,16,1);
        while (ring_buffer_get_fill_size(&ring) && pc_now()-t<450) pc_ms(3);
        unsigned elapsed=pc_now()-t;
        char log[72];
        snprintf(log,sizeof log,"I2S / %u FRAMES %u MS PEAK %u EN %u",written,elapsed,
                 rm_peak(),(unsigned)bk_gpio_get_output((gpio_id_t)RM_AMP));
        pc_log(log);
        if (written!=3840 || ring_buffer_get_fill_size(&ring) || elapsed<200 || elapsed>285) {
            trace_dma("I2S"); e=PC_TIMEOUT;
        }
        if (!burst && !e) pc_ms(125);
    }
    pc_ms(8);
    rm_stream_stop();
    return e;
}
