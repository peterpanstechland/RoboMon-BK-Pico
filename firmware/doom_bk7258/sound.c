#include "port.h"
#include "pipeline.h"
#include "mix.h"
#include "board.h"
#include <common/bk_include.h>
#include <os/os.h>
#include <driver/gpio.h>
#include <stdio.h>
#include <stdatomic.h>

extern unsigned j9_fill(void);
static _Atomic unsigned event_in,event_out;
static _Atomic int volume_mode=2,suspended,level;
static const char *messages[32];
static _Atomic unsigned missed,played,nonzero,starts,probe,queued,samples;
static beken_thread_t worker;
static int enabled,gain=14;
void game_sound(const char *name)
{
    unsigned i=event_in;
    if(!enabled || !volume_mode || suspended || i-event_out>=32)return;
    messages[i&31]=name;event_in=i+1;
}
void sound_test(void){game_sound("DSPISTOL");}
void sound_probe(void){if(enabled)probe=3*4096;}
void sound_map(int map){level=map;}
void sound_suspend(int muted){suspended=muted;}
int sound_cycle(void)
{
    volume_mode=(volume_mode+2)%3;
    sound_announce(volume_mode);
    return volume_mode;
}
void sound_announce(int mode)
{
    pc_log(mode==2?"AUDIO MUSIC AND FX":mode?"AUDIO FX":"AUDIO MUTED");
}
int sound_gain(int step)
{
    gain+=step;
    if(gain<0)gain=0;
    if(gain>25)gain=25;
    rm_volume(gain);
    return gain;
}

/* Same TX-only DMA stream as board 2.4. No D_IN mux on P8 (LCD D/C). */
static void mixer(void *arg)
{
    (void)arg;
    int prev=-1,old=-1;
    int16_t pcm[128];
    mix_rate rate={0};
    for(;;){
        unsigned fill=j9_fill();
        queued=fill;
        if(fill>=1152){pc_ms(4);continue;}
        if(!fill && played)missed++;
        int m=suspended?0:volume_mode,map=level;
        if(m!=old || map!=prev){
            if(m==2)mix_map(map);else mix_init();
            prev=map;old=m;
        }
        unsigned r=event_out;
        while(r!=event_in){
            if(m)mix_play(messages[r&31]);
            event_out=++r;
        }
        starts=mix_events();
        unsigned p=atomic_exchange(&probe,0);
        if(p)rate.tone=p;
        mix_output(&rate,m,pcm,128);
        if(rm_stream_push(pcm,128,1)!=128){missed++;pc_ms(4);}
        else played+=128;
        nonzero=rate.nonzero;
        samples=rate.samples;
    }
}
void sound_report(void)
{
    char text[128];
    snprintf(text,sizeof text,"J9 MODE %d VOL %d EN %u PCM %u SRC %u NZ %u FX %u PEAK %u Q %u GAP %u",
        enabled?volume_mode:-1,gain,(unsigned)bk_gpio_get_output((gpio_id_t)RM_AMP),
        played,samples,nonzero,starts,rm_peak(),queued,missed);
    pc_log(text);
}
void sound_init(void)
{
    if(rm_pin_setup() || rm_stream_start(48000)){
        pc_log("J9 I2S ERROR");return;
    }
    sound_gain(0);
    if(rtos_create_thread(&worker,BEKEN_DEFAULT_WORKER_PRIORITY-1,"mix",mixer,5120,0)){
        rm_stream_stop();pc_log("J9 MIX ERROR");return;
    }
    enabled=1;
    pc_ms(40);
    sound_report();
}
