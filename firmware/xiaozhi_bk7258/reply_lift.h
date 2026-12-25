/* Extra speech projection at 21..25. The normal playback path and this
 * path run in parallel, never multiply their gains together. This stage
 * consumes one already-decoded 20 ms block and adds no playback latency. */
#pragma once
#include <stdint.h>
#include "audio_meter.h"
#include "playback_gain.h"

typedef struct {
    int32_t bass, mid;
    unsigned env, gain;
} ReplyLift;

/* Suppress low-frequency excursions and preserve the consonant band.
 * Use the same first-order filters as the buffered microphone replay. */
static inline int reply_filter(ReplyLift *s,int sample)
{
    int hp=sample*256-s->bass;
    s->bass+=hp/16;
    s->mid+=(hp-s->mid)/3;
    int v=(hp+(hp-s->mid)*3/4)/256;
    return v>32767?32767:v< -32768?-32768:v;
}

static inline void lift_reply(ReplyLift *s,unsigned volume,const int16_t *src,
                              int16_t *normal,unsigned count)
{
    if (volume<=20 || volume>25 || !count) {
        *s=(ReplyLift){0};
        return;
    }
    /* Analyse using a copy. Replay the filter below instead of retaining
     * another frame on the audio worker's stack. */
    ReplyLift probe=*s;
    uint64_t power=0;
    for (unsigned i=0;i<count;i++) {
        int x=reply_filter(&probe,src[i]);
        power+=(uint64_t)(x*x);
    }
    unsigned rms=root_u64(power/count);
    /* Immediate attack, ~70 ms release. Keep silence and the noise
     * floor quiet. High peaks use the same rounded knee as the base path. */
    s->env=s->env*3/4;
    if (s->env<rms) s->env=rms;
    unsigned goal=PLAY_UNITY;
    if (s->env>=128) {
        goal=20000u*PLAY_UNITY/s->env;
        if (goal>8*PLAY_UNITY) goal=8*PLAY_UNITY;
        if (goal<PLAY_UNITY) goal=PLAY_UNITY;
        if (s->env<512) goal=PLAY_UNITY+(goal-PLAY_UNITY)*(s->env-128)/384;
    }
    unsigned start=s->gain?s->gain:PLAY_UNITY;
    unsigned end=goal>start?(start+goal+1)/2:goal;
    unsigned ramp=goal<start && count>32?32:count;
    unsigned mix=volume-20;
    for (unsigned i=0;i<count;i++) {
        int x=reply_filter(s,src[i]);
        int gain=i>=ramp?(int)end:(int)start+
                 ((int)end-(int)start)*(int)(i+1)/(int)ramp;
        int y=play_shape((int16_t)x,(unsigned)gain);
        int blend=(normal[i]*(int)(5-mix)+y*(int)mix)/5;
        normal[i]=(int16_t)(blend>PLAY_MAX?PLAY_MAX:blend< -PLAY_MAX?-PLAY_MAX:blend);
    }
    s->gain=end;
}
