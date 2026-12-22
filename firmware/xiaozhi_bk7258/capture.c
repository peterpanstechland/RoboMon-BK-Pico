/* Reuse the EVT TX path and instantiate the same DMA helper with independent RX storage. */
#include "audio.c"
#include <modules/aec_v3.h>
#include <modules/audio_vad.h>
#include <os/mem.h>
#include "duplex.h"
#include "rx.inc"
#include "audio_osi.inc"

static AECContext *aec;
static int16_t mic[2*N], ref[N], clean[N];
static unsigned delay=16;
static int active;

void echo_delay(unsigned samples)
{
    delay=samples;
    if (aec) aec_ctrl(aec,AEC_CTRL_CMD_SET_MIC_DELAY,delay);
}
int duplex_init(void)
{
    if (bk_audio_osi_funcs_init()!=BK_OK) {
        pc_log("AUDIO OSI INIT FAILED");
        return -1;
    }
    aec=psram_malloc(aec_size(1000));
    if (!aec) return -1;
    memset(aec,0,aec_size(1000));
    aec_init(aec,16000);
    aec_ctrl(aec,AEC_CTRL_CMD_SET_FLAGS,0x1f|AEC_DM_FLAG_MSK);
    aec_ctrl(aec,AEC_CTRL_CMD_SET_MAX_DELAY,1000);
    aec_ctrl(aec,AEC_CTRL_CMD_SET_DELAY_BUFF,(uint32_t)aec->refbuff);
    aec_ctrl(aec,AEC_CTRL_CMD_SET_DUAL_PERP,0);
    aec->interweave=1;
    aec->dist=2;
    aec->mic_swap=0;
    echo_delay(delay);
    uint32_t samples=0;
    aec_ctrl(aec,AEC_CTRL_CMD_GET_FRAME_SAMPLE,(uint32_t)&samples);
    return samples==N ? bk_aud_vad_init(N,16000) : -1;
}
void mute_now(void)
{
    rm_stream_stop();
    memset(ref,0,sizeof ref);
}
void duplex_end(void)
{
    mute_now();
    if (active) {
        bk_aud_adc_stop();
        rx_release_dma(false);
        bk_aud_adc_deinit();
        active=0;
    }
}
int duplex_begin(void)
{
    aud_adc_config_t cfg=DEFAULT_AUD_ADC_CONFIG();
    cfg.adc_chl=AUD_ADC_CHL_LR;
    cfg.adc_mode=AUD_ADC_MODE_DIFFEN;
    cfg.samp_rate=16000;
    cfg.adc_gain=0x22;
    if (bk_aud_adc_init(&cfg)!=BK_OK) return -1;
    active=1;
    pc_ms(160);
    uint32_t fifo;
    if (bk_aud_adc_set_mic_mode(AUD_MIC_BOTH,AUD_ADC_MODE_DIFFEN) ||
        bk_aud_adc_get_fifo_addr(&fifo) || rx_start_dma(false,fifo) || bk_aud_adc_start()) {
        duplex_end();
        return -1;
    }
    return 0;
}
/* One 20 ms tick. The preceding tick's J9 samples are the software reference. */
int capture_tick(int16_t *dst,unsigned *level)
{
    if (!active || ring_buffer_get_fill_size(&rx_ring)<sizeof mic) return -1;
    if (ring_buffer_read(&rx_ring,(uint8_t *)mic,sizeof mic)!=sizeof mic) return -1;
    aec_proc(aec,ref,mic,clean);
    memset(ref,0,sizeof ref);
    memcpy(dst,clean,sizeof clean);
    unsigned sum=0;
    for (int i=0;i<N;i++) sum+=clean[i]<0?-(int)clean[i]:clean[i];
    *level=sum/N;
    return bk_aud_vad_process(clean)==1;
}
int render_tick(const int16_t *src)
{
    if (!playing && rm_stream_start(16000)) return -1;
    unsigned t=pc_now();
    for (unsigned i=0;i<N;) {
        unsigned n=N-i>128?128:N-i;
        unsigned done=rm_stream_push(src+i,n,1);
        if (!done) {
            if (pc_now()-t>25) return -1;
            pc_ms(1);
        }
        for (unsigned j=i;j<i+done;j++) ref[j]=src[j]*(int)volume/100;
        i+=done;
    }
    return 0;
}
