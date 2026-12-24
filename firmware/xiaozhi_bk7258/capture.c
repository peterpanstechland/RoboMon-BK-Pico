/* Reuse the EVT TX path and instantiate the same DMA helper with independent RX storage. */
#include "audio.c"
#include <modules/aec_v3.h>
#include <os/mem.h>
#include "duplex.h"
#include "rx.inc"
#include "audio_osi.inc"

static AECContext *aec;
static int16_t mic[2*N], ref[N], clean[N], raw_mono[N];
static int raw_dc;
static unsigned delay=16, noise=80, speaker_energy, raw_level, clean_level;
static int active;

static unsigned avg_abs(const int16_t *p, int n)
{
    unsigned sum=0;
    for (int i=0;i<n;i++) sum+=p[i]<0?(unsigned)-(int)p[i]:(unsigned)p[i];
    return sum/(unsigned)n;
}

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
    /* Comfort noise is audible hiss on this board. Keep echo control and denoise. */
    aec_ctrl(aec,AEC_CTRL_CMD_SET_FLAGS,(0x1f & ~AEC_CNI_FLAG_MSK)|AEC_DM_FLAG_MSK);
    aec_ctrl(aec,AEC_CTRL_CMD_SET_DRC,0x18);
    aec_ctrl(aec,AEC_CTRL_CMD_SET_NS_LEVEL,2);
    aec_ctrl(aec,AEC_CTRL_CMD_SET_MAX_DELAY,1000);
    aec_ctrl(aec,AEC_CTRL_CMD_SET_DELAY_BUFF,(uint32_t)aec->refbuff);
    aec_ctrl(aec,AEC_CTRL_CMD_SET_DUAL_PERP,0);
    aec->interweave=1;
    aec->dist=2;
    aec->mic_swap=0;
    echo_delay(delay);
    uint32_t samples=0;
    aec_ctrl(aec,AEC_CTRL_CMD_GET_FRAME_SAMPLE,(uint32_t)&samples);
    /* Do not call the prebuilt VAD. Its jmp_buf is 92 bytes and this
     * toolchain's setjmp writes 160, which zeros audio_osi_funcs_p.
     * The next opus_encode then MemFaults and the board resets.
     * voice.c gates speech on the level returned below. */
    return samples==N ? 0 : -1;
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
    cfg.adc_gain=0x2d;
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
    unsigned fill;
    if (!active) return -1;
    fill=ring_buffer_get_fill_size(&rx_ring);
    if (fill<sizeof mic) return -1;
    /* A backlog is audio from before this tick. Playing it through AEC
     * bursts the speaker ahead of the reference and the echo trips barge-in. */
    while (fill>=sizeof mic*2) {
        if (ring_buffer_read(&rx_ring,(uint8_t *)mic,sizeof mic)!=sizeof mic) return -1;
        fill-=sizeof mic;
    }
    if (ring_buffer_read(&rx_ring,(uint8_t *)mic,sizeof mic)!=sizeof mic) return -1;
    for (int i=0;i<N;i++) {
        int x=((int)mic[2*i]+mic[2*i+1])/2;
        raw_dc+=(x-raw_dc)>>6;
        x-=raw_dc;
        if (x>32767) x=32767;
        if (x<-32768) x=-32768;
        raw_mono[i]=(int16_t)x;
    }
    raw_level=avg_abs(raw_mono,N);
    speaker_energy=avg_abs(ref,N);
    aec_proc(aec,ref,mic,clean);
    memset(ref,0,sizeof ref);
    memcpy(dst,clean,sizeof clean);
    clean_level=avg_abs(clean,N);
    *level=clean_level;
    /* Freeze the floor while the speaker is moving, so echo cannot train it. */
    if (speaker_energy<80) {
        if (clean_level<noise) noise=(noise*3+clean_level)/4;
        else if (clean_level<=noise+60) noise=(noise*31+clean_level)/32;
        if (noise<12) noise=12;
    }
    return clean_level>noise+180 && clean_level>160;
}
int capture_local(void)
{
    if (clean_level<160) return 0;
    if (speaker_energy>200 && clean_level*3u<raw_level) return 0;
    return clean_level>noise+180;
}
const int16_t *capture_mono(void) { return raw_mono; }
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
        for (unsigned j=i;j<i+done;j++) ref[j]=src[j]*(int)volume/VOLUME_DIV;
        i+=done;
    }
    return 0;
}
/* Two frames is the most the AEC delay window can still line up with.
 * Jitter sits in the Opus hold, not in this DMA. */
int render_play(const int16_t *src)
{
    if (playing && ring_buffer_get_fill_size(&ring)>=2u*N*4u) return 1;
    return render_tick(src);
}
int render_hold(void)
{
    static const int16_t z[N];
    if (!playing || ring_buffer_get_fill_size(&ring)>=2u*N*4u) return 0;
    return render_tick(z);
}
int render_drained(void)
{
    return !playing || ring_buffer_get_fill_size(&ring)<4u*N;
}
