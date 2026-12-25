/* Exercise local-only enrollment, storage, endpointing and matching.
 * No hardware, recorded speech, cloud traffic or audio output. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#define XZ_BT 1
#include "menu.h"
#include "wake_match.h"

static unsigned ticks, frame_count=1, panel_bad, opened, saved_size, fail_write;
static uint8_t storage[sizeof(WakeRecord)], idle_store[sizeof(WakeRecord)+2];
static unsigned idle_size;
static int bk_set_env_enhance(const char *key, const void *p, unsigned size)
{
    if (!strcmp(key,"xz_call_v1")) {
        assert(size==sizeof idle_store);
        if (fail_write) return 1;
        memcpy(idle_store,p,size);
        idle_size=size;
        return 0;
    }
    assert(!strcmp(key,"xz_return_v1") && size==sizeof storage);
    if (fail_write) return 1;
    memcpy(storage,p,size);
    saved_size=size;
    return 0;
}
static int bk_get_env_enhance(const char *key, void *p, unsigned size)
{
    if (!strcmp(key,"xz_call_v1")) {
        assert(size>=idle_size);
        memcpy(p,idle_store,idle_size);
        return (int)idle_size;
    }
    assert(!strcmp(key,"xz_return_v1") && size>=saved_size);
    memcpy(p,storage,saved_size);
    return (int)saved_size;
}
static int ef_del_env(const char *key)
{
    if (!strcmp(key,"xz_call_v1")) { idle_size=0; return 0; }
    assert(!strcmp(key,"xz_return_v1"));
    saved_size=0;
    return 0;
}
#define EF_NO_ERR 0
#define bk_save_env() 0
#define pc_now() ticks
#define panel_age() 0
#define psram_malloc malloc
#define scrub(p,n) memset(p,0,n)
#define pc_log(s) ((void)(s))
static void local_mic_end(void) { assert(opened); opened=0; }
static int duplex_begin(void) { assert(!opened); opened=1; return 0; }
static int capture_tick(int16_t *p,unsigned *level)
{
    assert(opened);
    memset(p,0,WK_N*sizeof *p);
    *level=0;
    return 0;
}
static unsigned quiet_reads, playback_reads;
static int uplink_tick(int16_t *p,unsigned *level)
{
    quiet_reads++;
    return capture_tick(p,level);
}
static void uplink_start(void) {}
static int echo_tick(int16_t *p,unsigned *level)
{
    playback_reads++;
    return capture_tick(p,level);
}
#define capture_tick echo_tick
#define capture_local() 0
#include "wake_mode.h"
#include "standby.h"

/* Stand-in cepstral trajectories, with different durations and ordering. */
static void pattern(WakeSpan *s,unsigned frames,bool reverse)
{
    memset(s,0,sizeof *s);
    s->count=s->voiced=frames;
    for (unsigned i=0;i<frames;i++) {
        unsigned u=reverse?frames-1-i:i;
        s->features[i][u*6/frames]=8;
        s->features[i][7+u*4/frames]=-4;
    }
}

static void call_test(void)
{
    WakeRecord prior=wake_saved;
    assert(wake_threshold && !opened);
    call_load();
    assert(!call_ui.enabled && !call_poll(true,true) && !opened);
    wake_nav=WAKE_SETUP;
    call_ui.request=CALL_LEARN;
    assert(!call_poll(false,true) && opened && call_ui.training);
    call_ui.request=CALL_CANCEL;
    assert(!call_poll(false,true) && !opened && !idle_size);
    call_ui.request=CALL_LEARN;
    assert(!call_poll(false,true) && opened);
    for (unsigned sample=0;sample<2;sample++) {
        ticks+=1200;
        assert(!call_poll(false,true));
        assert(wake_page==(sample?WK_SAY2:WK_SAY1));
        pattern(&wk->span,46+sample,true);
        for (unsigned i=0;i<WK_END;i++) assert(!call_poll(false,true));
    }
    assert(!opened && call_ui.notice==CN_SAVED && idle_size==sizeof(CallProfile));
    scrub(&call_profile,sizeof call_profile);
    call_load();
    assert(call_ui.saved && call_ui.enabled && call_limit);
    assert(!memcmp(&prior,&wake_saved,sizeof prior));
    assert(!memcmp(&prior,storage,sizeof storage));
    /* Cancel and timeout during retraining must not replace an enrolled phrase. */
    CallProfile saved=call_profile;
    call_ui.request=CALL_LEARN;
    assert(!call_poll(false,false) && !opened && call_ui.notice==CN_BUSY);
    for (unsigned timeout=0;timeout<2;timeout++) {
        call_ui.request=CALL_LEARN;
        assert(!call_poll(false,true) && opened);
        ticks+=1200;
        assert(!call_poll(false,true) && wake_page==WK_SAY1);
        pattern(&wk->span,45,false);
        for (unsigned i=0;i<WK_END;i++) assert(!call_poll(false,true));
        assert(wake_page==WK_PREP2);
        ticks+=1200;
        assert(!call_poll(false,true) && wake_page==WK_SAY2);
        if (timeout) ticks+=11000;
        else call_ui.request=CALL_CANCEL;
        assert(!call_poll(false,true) && !opened && !call_ui.training);
        assert(call_ui.notice==(timeout?CN_RETRY:CN_CANCEL));
        assert(!memcmp(idle_store,&saved,sizeof saved));
    }
    /* Opening the menu and going offline must both suspend monitoring. */
    assert(!call_poll(true,true) && !opened);
    wake_nav=HOME;
    ticks+=1200;
    assert(!call_poll(true,true) && opened && call_ui.monitor);
    wake_nav=SETUP;
    assert(!call_poll(true,true) && !opened);
    wake_nav=HOME;
    ticks+=1200;
    assert(!call_poll(true,true) && opened);
    assert(!call_poll(false,false) && !opened);
    ticks+=1200;
    assert(!call_poll(true,true) && opened);
    ticks+=500;
    wk->candidate=prior.sample[0];
    assert(!wake_candidate(WK_LISTEN));
    pattern(&wk->span,48,true);
    for (unsigned i=1;i<WK_END;i++) assert(!call_poll(true,true));
    assert(call_poll(true,true));
    assert(!opened && !call_owner && !call_ui.monitor && call_hits==1);
    assert(!wk->span.count && !wk->candidate.frames);
    assert(!call_poll(true,true) && !opened);
    wake_nav=WAKE_SETUP;
    call_ui.request=CALL_SWITCH;
    assert(!call_poll(true,true) && !call_ui.enabled && call_ui.saved);
    call_load();
    assert(!call_ui.enabled && call_ui.saved);
    wake_nav=HOME;
    ticks+=3000;
    assert(!call_poll(true,true) && !opened && !call_ui.monitor);
    wake_nav=WAKE_SETUP;
    call_ui.request=CALL_SWITCH;
    assert(!call_poll(true,true) && call_ui.enabled);
    fail_write=1;
    call_ui.request=CALL_SWITCH;
    assert(!call_poll(true,true) && call_ui.paused && call_ui.notice==CN_STORAGE);
    fail_write=0;
    /* Fail closed if either the switch or the template is corrupt. */
    idle_store[idle_size-1]^=1;
    call_load();
    assert(!call_ui.enabled && !call_limit);
    idle_store[idle_size-1]^=1;
    idle_store[0]^=1;
    call_load();
    assert(!call_ui.enabled && !call_limit);
    idle_store[0]^=1;
    call_load();
    call_ui.request=CALL_ERASE;
    assert(!call_poll(true,true) && !idle_size && !call_ui.saved && !opened);
    assert(!memcmp(storage,&prior,sizeof prior));
    wake_nav=HOME;
    puts("PASS standby enrollment, persistence, mic release, one trigger, independent Bluetooth record");
}

int main(void)
{
    wake_load();
    wake_enter();
    assert(!wake_threshold && !wake_poll(1) && !opened);
    wake_learn(3);
    assert(!opened && wake_page==WK_PAUSE);
    wake_learn(1);
    assert(opened && wake_page==WK_PREP1);
    ticks+=1200;
    assert(!wake_poll(1) && wake_page==WK_SAY1);
    int16_t silence[WK_N]={0};
    WakeSpan span={0};
    for (unsigned i=0;i<200;i++)
        assert(!wake_feed(&span,&wk->tables,silence,false,&wk->candidate));
    assert(span.lead==WK_LEAD && !span.count);
    memset(&span,0,sizeof span);
    /* Even if the VAD gets stuck high, an unbroken sound cannot trigger
     * repeatedly. It must end before the next attempt. */
    for (unsigned i=0;i<WK_MAX;i++)
        assert(!wake_feed(&span,&wk->tables,silence,true,&wk->candidate));
    assert(wake_feed(&span,&wk->tables,silence,true,&wk->candidate)==WK_LONG);
    assert(span.blocked);
    for (unsigned i=0;i<WK_END;i++)
        assert(!wake_feed(&span,&wk->tables,silence,false,&wk->candidate));
    assert(!span.blocked);
    pattern(&span,WK_MIN-1,false);
    assert(!wake_compress(&span,&wk->candidate));
    assert(!wake_length(25,60) && wake_length(50,48));
    assert(!wake_accept(0,0,0) && !wake_accept(100,400,250));
    /* A 380 ms fragment must not poison the pair. Replay the lengths
     * seen on the PicoCalc, then give two complete examples. */
    pattern(&span,19,false);
    assert(wake_compress(&span,&wk->candidate));
    assert(!wake_candidate(WK_SAY1) && wake_note==WH_SHORT && !saved_size);
    assert(wake_page==WK_PREP1 && opened);
    ticks+=1700;
    assert(!wake_poll(1) && wake_page==WK_SAY1 && !wake_note);
    pattern(&span,43,false);
    for (unsigned i=1;i<WK_END;i++)
        assert(!wake_feed(&span,&wk->tables,silence,false,&wk->candidate));
    assert(wake_feed(&span,&wk->tables,silence,false,&wk->candidate)==1);
    assert(!wake_candidate(WK_SAY1) && !saved_size && wake_page==WK_PREP2);
    ticks+=1200;
    assert(!wake_poll(2) && wake_page==WK_SAY2);
    WakePrint first=wk->draft.sample[0];
    wake_repeat(WK_SAY2,WH_SHORT);
    assert(opened && wake_page==WK_PREP2 && !saved_size);
    assert(!memcmp(&first,&wk->draft.sample[0],sizeof first));
    ticks+=1700;
    assert(!wake_poll(2) && wake_page==WK_SAY2);
    pattern(&span,40,false);
    assert(wake_compress(&span,&wk->candidate));
    assert(!wake_candidate(WK_SAY2) && saved_size && wake_page==WK_SAVED);
    unsigned limit=wake_threshold;
    assert(limit>0);
    wake_close();
    assert(!opened);
    memset(&wake_saved,0,sizeof wake_saved);
    wake_threshold=0;
    wake_load();
    assert(wake_threshold==limit);
    wake_enter();
    ticks+=400;
    assert(!wake_poll(3) && opened && wake_page==WK_LISTEN);
    pattern(&span,50,true);
    assert(wake_compress(&span,&wk->candidate));
    assert(!wake_candidate(WK_LISTEN));
    assert(!wake_poll(2));
    pattern(&wk->span,55,false);
    ticks+=500;
    for (unsigned i=1;i<WK_END;i++) assert(!wake_poll(2));
    assert(wake_poll(2) && wake_hits==1);
    wake_close();
    /* One bad first attempt followed by two matching examples. */
    wake_learn(2);
    pattern(&span,30,true);
    assert(wake_compress(&span,&wk->candidate));
    assert(!wake_candidate(WK_SAY1));
    pattern(&span,55,false);
    assert(wake_compress(&span,&wk->candidate));
    assert(!wake_candidate(WK_SAY2) && wake_note==WH_SPEED && opened);
    assert(wake_threshold==limit && wk->alternate.frames==55);
    pattern(&span,54,false);
    assert(wake_compress(&span,&wk->candidate));
    assert(!wake_candidate(WK_SAY2) && wake_page==WK_SAVED);
    assert(wake_saved.sample[0].frames==55 && wake_saved.sample[1].frames==54);
    limit=wake_threshold;
    ticks+=1200;
    assert(!wake_poll(3) && wake_page==WK_LISTEN);
    assert(quiet_reads && playback_reads);
    wake_close();
    wake_learn(2);
    assert(!wake_poll(3) && !opened && wake_page==WK_PAUSE);
    wake_learn(2);
    ticks+=1200;
    assert(!wake_poll(2));
    ticks+=10100;
    assert(!wake_poll(2) && !opened && wake_page==WK_RETRY && wake_note==WH_TIMEOUT);
    wake_learn(2);
    for (unsigned i=0;i<4;i++) wake_repeat(WK_SAY1,WH_SHORT);
    assert(!opened && wake_page==WK_RETRY && wake_threshold==limit);
    puts("PASS wake fragments, retained first, best pair, retry limit, mic routing");
    call_test();
    wake_learn(2);
    panel_bad=3;
    assert(!wake_poll(2) && !opened && wake_page==WK_FAULT);
    panel_bad=0;
    wake_learn(2);
    wk->draft=wake_saved;
    pattern(&span,45,true);
    assert(wake_compress(&span,&wk->draft.sample[1]));
    wake_store();
    assert(!opened && wake_page==WK_RETRY && wake_threshold==limit);
    fail_write=1;
    wake_learn(2);
    wk->draft=wake_saved;
    wake_store();
    assert(wake_page==WK_STORE_ERROR && !opened && wake_threshold==limit);
    saved_size--;
    wake_load();
    assert(!wake_threshold);
    saved_size++;
    storage[25]^=1;
    wake_load();
    assert(!wake_threshold);
    storage[25]^=1;
    wake_load();
    wake_forget();
    wake_forget();
    assert(wake_threshold==limit && !opened && wake_page==WK_CONFIRM);
    ticks+=500;
    wake_forget();
    wake_load();
    assert(!wake_threshold && !saved_size && wake_page==WK_ERASED);
    free(wk);
    printf("PASS local return: two examples, DTW, reject, timeout, reload, corruption, erase (%u bytes)\n",
           (unsigned)sizeof storage);
    return 0;
}
