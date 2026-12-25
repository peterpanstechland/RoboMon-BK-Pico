/* Both differential inputs feed SDK dual AEC. The far end is the recent
 * PWM compare history, including gain changes and all output gaps. */
#include "board.h"
#include "pc_speaker.h"
#include "pc_mic.h"
#include <common/bk_include.h>
#include <string.h>
#include <stdio.h>
#include <stdatomic.h>
#include <modules/aec_v3.h>
#include <modules/pm.h>
#include <os/mem.h>
#include "duplex.h"
#include "speech_level.h"
#include "near_input.h"
#include "playback_gain.h"
#include "reply_lift.h"
#include "double_talk.h"
#include "audio_meter.h"
static NearInput uplink;
static unsigned worst_gap, max_pairs, skip_base, first_ms, span_ms;

void uplink_start(void)
{
    near_start(&uplink);
    skip_base=pc_mic_skipped_blocks();
    worst_gap=max_pairs=first_ms=span_ms=0;
}

void uplink_report(void)
{
    char line[108];
    snprintf(line,sizeof line,"ADC FIFO %u %u %u",max_pairs,
             pc_mic_skipped_blocks()-skip_base,span_ms);
    pc_log(line);
    snprintf(line,sizeof line,"INPUT %u %u %u %u %u %u %u %u",uplink.frames,
             uplink.chosen+1,uplink.strength[0],uplink.strength[1],uplink.peak,
             uplink.limited,uplink.floor,worst_gap);
    pc_log(line);
}
static SpeechLevel speech_level;
#include "audio_osi.inc"

static AECContext *aec;
static int16_t mic[2*N], ref[N], clean[N], raw_mono[N];
static int raw_dc;
static unsigned delay=16, noise=24, speaker_energy, raw_level, clean_level;
static int active;
static unsigned last_frame;
static _Atomic unsigned volume = 12;
unsigned xz_audio_volume(void) { return volume; }
static unsigned levels[2];
static int lpf[2];

unsigned mic_level(unsigned ch) { return ch < 2 ? levels[ch] : 0; }
void rm_volume(unsigned value) { if (value <= 25) volume = value; }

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
    pc_spk_cut();
    memset(ref, 0, sizeof ref);
}

static void capture_end(int close_pwm)
{
    if (active) pc_mic_close();
    if (close_pwm) render_end();
    if (active) bk_pm_module_vote_cpu_freq(PM_DEV_ID_AUDIO, PM_CPU_FRQ_DEFAULT);
    active = 0;
    pc_mic_clear(mic, sizeof mic);
    pc_mic_clear(ref, sizeof ref);
    pc_mic_clear(clean, sizeof clean);
    pc_mic_clear(raw_mono, sizeof raw_mono);
    levels[0] = levels[1] = 0;
}

void duplex_end(void) { capture_end(1); }
/* The A2DP consumer still owns PWM during enrollment and detection. */
void local_mic_end(void) { capture_end(0); }

int duplex_active(void) { return active; }

int duplex_begin(void)
{
    if (active) return -1;
    /* Request a faster audio clock as in the SDK recorder. Release the frequency request
     * on every exit, including an ADC setup failure. */
    if (bk_pm_module_vote_cpu_freq(PM_DEV_ID_AUDIO, PM_CPU_FRQ_320M) != BK_OK)
        return -1;
    if (pc_mic_open()) {
        bk_pm_module_vote_cpu_freq(PM_DEV_ID_AUDIO, PM_CPU_FRQ_DEFAULT);
        return -1;
    }
    active = 1;
    lpf[0] = lpf[1] = raw_dc = 0;
    speech_level = (SpeechLevel){24,256};
    noise = 24;
    last_frame = pc_now();
    return 0;
}

/* Aggregate counts before the volume multiplier. Only accepted blocks
 * count. Never retain a PCM buffer as part of diagnostics. */
typedef struct {
    PlayGain level;
    ReplyLift lift;
    uint64_t dry, wet;
    unsigned samples, peak;
} ReplyOutput;
static DoubleTalk talk;
static DoubleTalkWork talk_work;
static int16_t recent_pwm[2*BLOCK+DT_LAG];
static bool tracking;
static unsigned worst_us, onset, fresh;
_Static_assert((int)N==(int)BLOCK,"One detector block per capture tick");
static ReplyOutput reply;
static int16_t rendered[N];

int render_begin(void)
{
    reply=(ReplyOutput){0};
    int rc=pc_spk_open();
    tracking=rc==0;
    talk=(DoubleTalk){0};
    worst_us=0;
    return rc;
}

void render_end(void)
{
    pc_spk_close();
    if (reply.samples) {
        char line[96];
        snprintf(line,sizeof line,"OUT REPLY %u %u %u %u %u",
                 reply.samples,root_u64(reply.dry/reply.samples),
                 root_u64(reply.wet/reply.samples),reply.peak,volume);
        pc_log(line);
    }
    if (tracking && talk.frames) {
        char line[80];
        snprintf(line,sizeof line,"DT PROBE %u %u",talk.probes,talk.foreground);
        pc_log(line);
        snprintf(line,sizeof line,"DT BAND %u",talk.band_votes);
        pc_log(line);
        snprintf(line,sizeof line,"DT END %u %u %u %u",talk.frames,talk.learned,
                 talk.candidates,worst_us);
        pc_log(line);
    }
    tracking=false;
    talk=(DoubleTalk){0};
    pc_mic_clear(&talk_work,sizeof talk_work);
    pc_mic_clear(recent_pwm,sizeof recent_pwm);
    reply=(ReplyOutput){0};
    pc_mic_clear(rendered,sizeof rendered);
}

static int capture_block(int16_t *dst, unsigned *level, int near_end)
{
    if (!active) return -2;
    /* One 20 ms frame. A tight loop used to drain the ring in a few
     * milliseconds, so barge-in grace expired before any real speech
     * and the speaker was fed in a burst. */
    /* Only the interrupted turn still has an open, muted PWM stream.
     * Let the DMA clock pace this case. A 25 ms Opus call can leave more
     * than one frame available. Do not throw away the next consonant. */
    bool ordered=tracking && near_end;
    if (!ordered && pc_now() - last_frame < 20)
        return -1;
    int rc = ordered ? pc_mic_poll_ordered(mic,2*N) : pc_mic_poll(mic,2*N);
    /* A ready block is always consumed. The old check discarded it once
     * 400 ms had passed since open, which is what F1 hit: the first poll
     * landed on that deadline and the screen became a network error. */
    if (rc < 0) {
        pc_log("MIC / POLL FAIL");
        return -2;
    }
    if (!rc) {
        if (pc_now() - last_frame > 1500) {
            pc_log("MIC / STALL");
            return -2;
        }
        return -1;
    }
    /* Keep the 20 ms cadence across a short encoder stall. The DMA reader
     * drops older samples when more than two blocks are already queued. */
    unsigned now = pc_now();
    if (near_end && uplink.frames && now-last_frame>worst_gap) worst_gap=now-last_frame;
    if (ordered) last_frame=now;
    else last_frame = now - last_frame >= 40 ? now - 20 : last_frame + 20;
    /* The ADC ring and PWM timer run independently. Account for queued
     * stereo pairs before searching the acoustic lag. Never learn stale
     * audio after a DMA pause. Bluetooth and ordinary listening bypass it. */
    unsigned queued=pc_mic_pending_pairs();
    if (near_end) {
        if (queued>max_pairs) max_pairs=queued;
        if (!uplink.frames) first_ms=now;
        if (uplink.frames==49) span_ms=now-first_ms;
    }
    onset=0;
    talk.support=0;
    fresh=tracking && !near_end && queued<=BLOCK;
    if (fresh) {
        uint64_t start=pc_microseconds();
        pc_spk_reference(recent_pwm,DT_LAG+BLOCK+queued);
        memcpy(ref,recent_pwm+DT_LAG,sizeof ref);
        dt_frame(&talk,&talk_work,mic,recent_pwm);
        if (dt_foreground(&talk)) {
            talk.foreground++;
            if (!talk.support) {
                talk.support=1;
                talk.candidates++;
            }
        }
        unsigned us=(unsigned)(pc_microseconds()-start);
        if (us>worst_us) worst_us=us;
    } else pc_spk_reference(ref,N);
    for (unsigned ch = 0; ch < 2; ++ch) {
        uint64_t power = 0;
        for (unsigned i = 0; i < N; ++i) {
            int sample = mic[2*i+ch];
            lpf[ch] += (sample*256 - lpf[ch])/64;
            int ac = sample - lpf[ch]/256;
            power += (int64_t)ac * ac;
            if (near_end) mic[2*i+ch]=(int16_t)(ac>32767?32767:ac<-32768?-32768:ac);
        }
        levels[ch] = root_u64(power/N);
    }
    if (near_end) {
        unsigned channel=near_select(&uplink,levels[0],levels[1]);
        for (unsigned i=0;i<N;i++) dst[i]=mic[2*i+channel];
        return near_condition(&uplink,dst,N,level);
    }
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
    if (tracking && queued<=BLOCK && (talk.support || talk.frames%10==0)) {
        char line[112];
        snprintf(line,sizeof line,"DT FRAME %u %u %u %u %u %u %u %u %u %u %u %u",
                 talk.frames,talk.far,talk.rms[0],talk.rms[1],talk.echo[0],talk.echo[1],
                 talk.pair,talk.expected[0],talk.expected[1],clean_level,talk.lag,talk.support);
        pc_log(line);
    }
    if (speaker_energy < 80) noise = voice_floor(&speech_level, clean_level);
    *level = normalize_speech(&speech_level, dst, N, clean_level);
    /* Never feed the reconstructed onset back into the gate. */
    if (fresh && dt_foreground(&talk)) {
        /* Once playback has fallen and the two capsules still agree, use
         * aligned foreground PCM even when the AEC outputs a loud tail. */
        onset=1;
        if (dt_recover(&talk,&talk_work,dst,0)) onset=2;
    } else if (fresh && (talk.spatial || dt_near(&talk))) {
        onset=1;
        if (dt_recover(&talk,&talk_work,dst,clean_level) ||
            (talk.spatial && dt_restore_bands(&talk_work.bands,dst,clean_level))) onset=2;
    }
    return clean_level > noise*2 + 24 && *level > 160;
}
int capture_tick(int16_t *dst, unsigned *level) { return capture_block(dst,level,0); }
int uplink_tick(int16_t *dst, unsigned *level) { return capture_block(dst,level,1); }

unsigned capture_reference_level(void) { return speaker_energy; }
void capture_probe(void)
{
    if (fresh && dt_probe(&talk)) pc_spk_duck();
}
unsigned capture_onset(void) { return onset; }
unsigned capture_overlap(void) { return tracking?talk.support:0; }
int capture_local(void)
{
    if (clean_level < 95) return 0;
    if (speaker_energy>200 && clean_level*3u<raw_level) return 0;
    /* At high PWM gain an abrupt syllable from the carrier can trip the
     * near-end gate. Require a stronger residual while the speaker is loud. */
    if (speaker_energy > 1000 && clean_level * 10u < speaker_energy) return 0;
    return clean_level > noise*3 + 48;
}
const int16_t *capture_mono(void) { return raw_mono; }
int render_tick(const int16_t *src)
{
    unsigned vol=volume;
    PlayGain next=reply.level;
    play_block(&next,PLAY_REPLY,vol,src,rendered,N);
    ReplyLift next_lift=reply.lift;
    lift_reply(&next_lift,vol,src,rendered,N);
    int rc=pc_spk_push(rendered,N,vol);
    if (rc) return rc; /* Retry with the same envelope and decoder samples. */
    reply.level=next;
    reply.lift=next_lift;
    for (unsigned i=0;i<N;i++) {
        int a=src[i], b=rendered[i];
        reply.dry+=(uint64_t)(a*a);
        reply.wet+=(uint64_t)(b*b);
        if (play_abs(b)>reply.peak) reply.peak=play_abs(b);
    }
    reply.samples+=N;
    return 0;
}

int render_play(const int16_t *src)
{
    /* Four frames is 80 ms. Two frames ran dry while AEC was still working,
     * and each dry sample slews the PWM toward silence. That is the crackle. */
    if (pc_spk_pending() >= 4u*N) return 1;
    return render_tick(src);
}

/* Empty queue slews back to zero PCM in the timer ISR. */
int render_hold(void) { return 0; }
int render_drained(void) { return pc_spk_pending() == 0; }
