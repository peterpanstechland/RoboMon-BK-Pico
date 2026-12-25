/* Synthetic two-mic and reference frames only. No captures or network. */
#include <assert.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include "gate.h"
#include "double_talk.h"

static uint32_t rng=42;
static int16_t far_pcm[DT_LAG+BLOCK],pair[2*BLOCK];
static DoubleTalkWork workspace;
static DoubleTalk state;
static Gate gate;
static int signal_sample(void)
{
    rng=rng*1664525u+1013904223u;
    return (int)(rng>>16)-32768;
}
static unsigned frame(unsigned kind,unsigned lag)
{
    int last=0;
    memmove(far_pcm,far_pcm+BLOCK,DT_LAG*sizeof *far_pcm);
    for (unsigned i=0;i<BLOCK;i++) {
        last=last/2+signal_sample()/2;
        far_pcm[i+DT_LAG]=(int16_t)last;
    }
    int prev=0;
    for (unsigned i=0;i<BLOCK;i++) {
        const int16_t *r=far_pcm+DT_LAG+i-lag;
        int x=r[0]/96+r[-8]/224+signal_sample()/4096;
        int y=r[-2]/134-r[-12]/260+signal_sample()/4096;
        int voice=signal_sample()/28;
        if (kind==1) { x+=voice; y+=prev*4/5; }
        if (kind==2) x+=voice;
        if (kind==3) { x+=voice; y+=signal_sample()/28; }
        if (kind==4) { x*=5; y*=5; }
        if (kind==5) y=0;
        if (kind==6) { x=32767; y=-32768; }
        pair[2*i]=(int16_t)x;
        pair[2*i+1]=(int16_t)y;
        prev=voice;
    }
    return dt_frame(&state,&workspace,pair,far_pcm);
}

static int feed(unsigned kind,unsigned lag)
{
    unsigned vote=frame(kind,lag);
    return interrupt_reply(&gate,1,2000,180,25,state.far,vote);
}

static void scenario(unsigned lag,int mode)
{
    state=(DoubleTalk){0};
    gate=(Gate){0};
    barge_set(mode);
    for (unsigned i=0;i<50;i++) {
        assert(!feed(0,lag));
        if (i>10) {
            assert(state.lag==lag);
            assert(state.echo[0]>180 && state.echo[1]>180);
        }
    }
    assert(state.learned>=8);
    for (unsigned bad=2;bad<=6;bad++)
        for (unsigned i=0;i<12;i++) assert(!feed(bad,lag));
    for (unsigned i=0;i<10;i++) assert(!feed(0,lag));
    /* A correlated, brief noise alone cannot cut the reply. */
    assert(!feed(1,lag));
    for (unsigned i=0;i<12;i++) assert(!feed(0,lag));
    for (unsigned i=0;i<20;i++) {
        if (feed(1,lag)) {
            assert(mode!=3 && i>=(mode==1?4u:6u) && i<10);
            return;
        }
    }
    assert(mode==3);
}

static void restore_test(void)
{
    int16_t out[BLOCK]={0};
    state=(DoubleTalk){0};
    for (int i=0;i<15;i++) {
        frame(0,31);
        assert(!dt_recover(&state,&workspace,out,0));
    }
    frame(1,31);
    assert(dt_near(&state));
    assert(!dt_recover(&state,&workspace,out,20000));
    assert(dt_recover(&state,&workspace,out,2));
    int64_t dot=0;
    unsigned peak=0;
    for (unsigned i=0;i<BLOCK;i++) {
        dot+=out[i]*workspace.a[i];
        unsigned mag=out[i]<0?-out[i]:out[i];
        if (mag>peak) peak=mag;
    }
    assert(dot>0 && peak>1000 && peak<=24000);
    for (unsigned k=2;k<=6;k++) {
        frame(k,31);
        assert(!dt_recover(&state,&workspace,out,1));
    }
    /* A short room reflection after output stops must not count as a
     * vote while the room is quiet, even if recovery remains available. */
    memset(far_pcm,0,sizeof far_pcm);
    memset(pair,0,sizeof pair);
    assert(!dt_frame(&state,&workspace,pair,far_pcm));
    assert(!dt_recover(&state,&workspace,out,0));
    puts("PASS coherent near onset, suppressed AEC, echo-only and invalid mic veto, peak bound");
}

/* A weaker synthetic source overlaps a louder, disjoint far end.
 * Keep its level below the time-domain gate on both mic channels. */
static void quieter_source_test(void)
{
    state=(DoubleTalk){0};
    gate=(Gate){0};
    barge_set(1);
    for (int t=0;t<32;t++) {
        for (int i=0;i<BLOCK+DT_LAG;i++)
            far_pcm[i]=(int16_t)(dt_cos[i*19%BLOCK]*21+dt_cos[i*44%BLOCK]*14);
        for (int i=0;i<BLOCK;i++) {
            int echo=far_pcm[i+DT_LAG-32];
            int near=t<25?0:dt_cos[i*6%BLOCK]+dt_cos[i*13%BLOCK]+dt_cos[i*29%BLOCK];
            pair[2*i]=(int16_t)(echo/7+near);
            pair[2*i+1]=(int16_t)(echo/5+near);
        }
        unsigned support=dt_frame(&state,&workspace,pair,far_pcm);
        if (t<25) {
            assert(!support && !state.spatial);
            continue;
        }
        assert(state.rms[0]<state.expected[0]*4/3);
        assert(state.rms[1]<state.expected[1]*4/3);
        assert(support && state.spatial);
        int16_t restored[BLOCK]={0};
        assert(dt_restore_bands(&workspace.bands,restored,1));
        int64_t desired=0,leak=0;
        for (int i=0;i<BLOCK;i++) {
            desired+=(int64_t)restored[i]*dt_cos[i*13%BLOCK];
            leak+=(int64_t)restored[i]*dt_cos[i*19%BLOCK];
        }
        if (desired<0) desired=-desired;
        if (leak<0) leak=-leak;
        assert(desired>5*leak);
        if (interrupt_reply(&gate,0,0,180,25,state.far,support)) {
            assert(t==29 && state.band_votes==5);
            puts("PASS quieter source under continuous louder playback, common bins, prefix recovery");
            return;
        }
    }
    assert(0);
}

static void probe_test(void)
{
    DoubleTalk d={.frames=22,.learned=18,.far=12500,.pair=230,
                  .rms={830,870},.expected={1700,2400},.echo={76,80}};
    assert(!dt_probe(&d));
    ++d.frames;
    assert(dt_probe(&d));
    unsigned start=d.frames;
    assert(!dt_foreground(&d));
    d.frames+=3;
    assert(!dt_foreground(&d)); /* Output did not fall. */
    d.far=850;
    assert(dt_foreground(&d));
    d.rms[1]=20;
    assert(!dt_foreground(&d));
    d.rms[1]=870;
    d.echo[0]=235;
    assert(!dt_foreground(&d)); /* Still tracks playback. */
    d.echo[0]=68;
    d.frames=start+11;
    assert(!dt_foreground(&d));
    d.far=12500;
    while (d.frames<start+50) {
        assert(!dt_probe(&d));
        d.frames++;
    }
    assert(!dt_probe(&d));
    d.frames++;
    assert(dt_probe(&d) && d.probes==2);
    puts("PASS brief attenuation, human confirmation, echo veto and cooldown");
}

int main(void)
{
    probe_test();
    quieter_source_test();
    restore_test();
    for (unsigned lag=0;lag<=116;lag+=29)
        for (int mode=1;mode<=3;mode++) scenario(lag,mode);
    puts("PASS two-mic double talk, five delays, echo, gain step, single mic, independent noise, DC, off");
    return 0;
}
