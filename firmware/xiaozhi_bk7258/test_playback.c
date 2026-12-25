/* Synthetic inputs only. Compare pre/post digital RMS, not acoustic SPL. */
#include <assert.h>
#include <math.h>
#include "bt_bands.h"
#include "bt_pcm.h"
#include <stdio.h>
#include <string.h>
#include "playback_gain.h"
#include "reply_lift.h"
#include "pc_pwm_duty.h"
#include "audio_meter.h"

/* Exercise the actual streaming adapter with a full PWM queue on the
 * first attempt. One retry must not apply gain or consume input twice. */
#include "board.h"
#include "pc_speaker.h"
static unsigned now_ms, playback_volume, attempts, pushed, pwm_open;
static int16_t first_push[BT_PCM_MAX];
unsigned pc_spk_pending(void) { return 1280; }
static unsigned push_count;
uint32_t pc_now(void) { return now_ms; }
void pc_ms(unsigned ms) { now_ms+=ms; }
unsigned xz_audio_volume(void) { return playback_volume; }
int pc_spk_open(void) { assert(!pwm_open); pwm_open=1; return 0; }
void pc_spk_close(void) { assert(pwm_open); pwm_open=0; }
int pc_spk_push(const int16_t *p,unsigned n,unsigned volume)
{
    assert(pwm_open && n && n<=BT_PCM_MAX && volume==playback_volume);
    if (!(attempts++%2)) {
        memcpy(first_push,p,n*sizeof *p);
        push_count=n;
        return 1;
    }
    assert(n==push_count && !memcmp(first_push,p,n*sizeof *p));
    pushed+=n;
    return 0;
}
static void phone_test(void)
{
    const unsigned rates[]={16000,32000,44100,48000};
    int16_t src[256];
    for (unsigned i=0;i<256;i++) src[i]=4096;
    for (unsigned i=0;i<sizeof rates/sizeof rates[0];i++) {
        for (unsigned run=0;run<2;run++) {
            playback_volume=run?12:25;
            assert(!rm_stream_start(rates[i]));
            assert(!rm_peak());
            pushed=attempts=0;
            for (unsigned pos=0;pos<rates[i];pos+=128) {
                unsigned n=rates[i]-pos;
                if (n>128) n=128;
                assert(rm_stream_push(src,n,2)==n);
            }
            assert(pushed==16000 && !(attempts%2));
            assert(rm_peak()==(run?4096u:12288u));
            rm_stream_stop();
            assert(!pwm_open && !rm_peak());
        }
    }
    puts("PASS A2DP output at four rates, volume bypass, gain, retry and restart");
}

/* Test the real decoder-to-PWM adapter at all supported rates. A
 * synthetic sine should light its own band most strongly, and a pause
 * must clear both the bars and the stored filter history. */
static void spectrum_test(void)
{
    const unsigned centers[]={94,172,312,562,1000,1780,3150,5500};
    const unsigned rates[]={16000,32000,44100,48000};
    int16_t src[128];
    playback_volume=12;
    for (unsigned r=0;r<4;r++) {
        for (unsigned k=0;k<8;k++) {
            unsigned rate=rates[r];
            assert(!rm_stream_start(rate) && !bt_spectrum());
            for (unsigned i=0;i<rate/4;i+=128) {
                for (unsigned j=0;j<128;j++)
                    src[j]=(int16_t)(7000*sin(6.283185307179586*centers[k]*(i+j)/rate));
                assert(rm_stream_push(src,128,1)==128);
            }
            unsigned mask=bt_spectrum(), dominant=(mask>>(4*k))&15;
            assert(dominant>=9);
            for (unsigned i=0;i<8;i++)
                if (i!=k) assert(((mask>>(4*i))&15)<dominant);
            if (!k) {
                memset(src,0,sizeof src);
                for (unsigned i=0;i<rate;i+=128) assert(rm_stream_push(src,128,1)==128);
                assert(!bt_spectrum());
            }
            rm_stream_stop();
            assert(!bt_spectrum());
        }
    }
    puts("PASS 8 live display bands at 4 input rates, silence, stop and restart");
}

static unsigned rms(const int16_t *p,unsigned n)
{
    uint64_t energy=0;
    for (unsigned i=0;i<n;i++) energy+=(uint64_t)(p[i]*p[i]);
    return root_u64(energy/n);
}

static void stream_test(enum PlaySource path,unsigned n)
{
    int16_t src[320],wet[320],inplace[320];
    PlayGain a={0},b={0};
    for (unsigned i=0;i<n;i++) src[i]=reference16[i%16]/2;
    for (unsigned block=0;block<100;block++) {
        memcpy(inplace,src,n*sizeof *src);
        play_block(&a,path,25,src,wet,n);
        play_block(&b,path,25,inplace,inplace,n);
        assert(!memcmp(wet,inplace,n*sizeof *wet));
        assert(a.peak==b.peak && a.gain==b.gain);
    }
    unsigned before=rms(src,n),after=rms(wet,n);
    assert(after>before*3/2);
    printf("PASS path %d, %u samples, PCM RMS %u -> %u\n",path,n,before,after);
    /* Sudden full-scale transient, then quiet audio and digital silence. */
    for (unsigned i=0;i<n;i++) src[i]=(i%2)?32767:-32768;
    play_block(&a,path,25,src,wet,n);
    for (unsigned i=0;i<n;i++) {
        assert(play_abs(wet[i])<=PLAY_MAX);
        assert((src[i]<0)==(wet[i]<0));
    }
    if (path!=PLAY_CLIP) assert(a.gain<2*PLAY_UNITY);
    for (unsigned i=0;i<n;i++) src[i]=reference16[i%16]/2;
    play_block(&a,path,12,src,wet,n);
    assert(!memcmp(src,wet,n*sizeof *src));
    memset(src,0,sizeof src);
    play_block(&a,path,25,src,wet,n);
    for (unsigned i=0;i<n;i++) assert(!wet[i]);
    a=(PlayGain){0};
    for (unsigned i=0;i<n;i++) src[i]=(i%2)?28:-28;
    play_block(&a,path,25,src,wet,n);
    assert(!memcmp(src,wet,n*sizeof *src));
}

/* Procedural stepped speech-like levels at fixed frequencies. No audio
 * leaves the test. Challenge the peak tracker with sparse transients. */
static void projection_test(void)
{
    PlayGain base={0};
    ReplyLift lift={0};
    int16_t input[320],legacy[320],boosted[320];
    uint64_t dry=0,prior=0,present=0;
    for (unsigned k=0;k<200;k++) {
        int scale=k%40<10?0:k%40<24?2:1;
        for (unsigned i=0;i<320;i++) {
            int x=reference16[(i/5)%16]/2+reference16[(i*2)%16]/6;
            input[i]=(int16_t)(x*scale);
        }
        if (k%40==14) input[120]=-27000;
        play_block(&base,PLAY_REPLY,25,input,legacy,320);
        memcpy(boosted,legacy,sizeof legacy);
        lift_reply(&lift,25,input,boosted,320);
        for (unsigned i=0;i<320;i++) {
            assert(play_abs(boosted[i])<=PLAY_MAX);
            if (k%40==6) assert(!boosted[i]);
            dry+=(uint64_t)(input[i]*input[i]);
            prior+=(uint64_t)(legacy[i]*legacy[i]);
            present+=(uint64_t)(boosted[i]*boosted[i]);
        }
    }
    printf("Reply levels %u -> %u -> %u RMS\n",root_u64(dry/64000),
           root_u64(prior/64000),root_u64(present/64000));
    assert(present>prior);
    for (unsigned v=0;v<=25;v++) {
        for (unsigned i=0;i<320;i++) input[i]=i&1?-32768:32767;
        play_block(&base,PLAY_REPLY,v,input,legacy,320);
        memcpy(boosted,legacy,sizeof legacy);
        lift_reply(&lift,v,input,boosted,320);
        if (v<=20) assert(!memcmp(boosted,legacy,sizeof legacy));
        else for (unsigned i=0;i<320;i++) assert(play_abs(boosted[i])<=PLAY_MAX);
    }
    puts("PASS reply dynamics, silence, loud transients, range and bypass");
}

int main(void)
{
    projection_test();
    for (unsigned d=SPK_MIN;d<=SPK_PERIOD-SPK_MIN;d++) {
        unsigned prev=d;
        for (unsigned r=PC_DUCK_TOTAL;r>0;r--) {
            unsigned cur=pc_duck_duty(d,r);
            assert(cur<=prev+3 && prev<=cur+3);
            if (d>SPK_CENTER) assert(cur<=d && cur>=SPK_CENTER);
            else assert(cur>=d && cur<=SPK_CENTER);
            if (r==PC_DUCK_OUT) assert(cur+21>=SPK_CENTER && cur<=SPK_CENTER+21);
            prev=cur;
        }
        assert(pc_duck_duty(d,0)==d && pc_duck_duty(d,PC_DUCK_TOTAL)==d);
    }
    puts("PASS temporary duck ramp, polarity, zero bias and automatic release");
    for (int x=-32768;x<=32767;x++) {
        assert(play_shape((int16_t)x,256)==x);
        assert(pc_live_compare((int16_t)x,0)==SPK_CENTER);
        for (unsigned gain=257;gain<=1024;gain+=13) {
            int y=play_shape((int16_t)x,gain);
            assert(play_abs(y)<=PLAY_MAX && (x<0)==(y<0));
            if (play_abs(x)<=PLAY_MAX) assert(play_abs(y)>=play_abs(x));
            assert(pc_live_compare((int16_t)y,25)>=SPK_MIN);
            assert(pc_live_compare((int16_t)y,25)<=SPK_PERIOD-SPK_MIN);
        }
    }
    for (unsigned path=PLAY_REPLY;path<=PLAY_CLIP;path++) {
        for (unsigned peak=0;peak<=32768;peak+=61) {
            unsigned last=PLAY_UNITY;
            for (unsigned v=0;v<=25;v++) {
                unsigned g=play_target(peak,v,(enum PlaySource)path);
                assert(g>=last && g<=1024);
                if (v<=12) assert(g==PLAY_UNITY);
                last=g;
            }
        }
    }
    for (unsigned begin=SPK_MIN;begin<=SPK_PERIOD-SPK_MIN;begin++) {
        for (unsigned cut=0;cut<2;cut++) {
            PcStreamTail tail={0};
            unsigned last=begin;
            for (unsigned i=0;i<SPK_GAP+SPK_FADE;i++) {
                unsigned d=pc_idle_duty(&tail,last,cut && !i,0);
                if (i<SPK_GAP && !cut) assert(d==begin);
                if (last>SPK_CENTER) assert(d>=SPK_CENTER && d<=last);
                else assert(d>=last && d<=SPK_CENTER);
                assert(play_abs((int)d-(int)last)<=8);
                last=d;
            }
            assert(last==SPK_CENTER);
            assert(pc_idle_duty(&tail,begin,0,1)==begin);
        }
    }
    puts("PASS cut, underrun, jitter hold and shutdown parking for all PWM duties");
    int16_t old[3840],tone[3840];
    for (unsigned i=0;i<3840;i++) {
        old[i]=(int16_t)edge_scale(burst_pcm(i)*3,i,3840);
        assert(play_tone(old[i],12)==old[i]);
        tone[i]=play_tone(old[i],25);
        assert(play_abs(tone[i])<=PLAY_MAX);
    }
    assert(tone[164]==PLAY_MAX && tone[172]==-PLAY_MAX);
    assert(!tone[0] && !tone[3839]);
    printf("PASS reference RMS %u -> %u, peak %d\n",rms(old,3840),rms(tone,3840),tone[164]);
    phone_test();
    spectrum_test();
    stream_test(PLAY_REPLY,320);
    stream_test(PLAY_PHONE,46);
    stream_test(PLAY_PHONE,43);
    stream_test(PLAY_CLIP,320);
    puts("PASS gain, signed range, headroom, mute, bypass, transients and in-place conversion");
    return 0;
}
