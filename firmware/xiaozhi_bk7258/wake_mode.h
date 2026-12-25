/* Offline detector shared by the idle home screen and A2DP.
 * A physical key is required to enroll or forget a phrase. */
#pragma once
#include "wake_ui.h"
#include "wake_match.h"
#include "call_profile.h"

typedef struct {
    WakeTables tables;
    WakeSpan span;
    WakeRecord draft;
    WakePrint candidate, alternate;
    unsigned attempt;
    bool playback;
} WakeWork;
static WakeWork *wk;
static WakeRecord wake_saved;
static const char wake_key[]="xz_return_v1";
static unsigned wake_threshold, wake_at, wake_blocks, wake_hits;
static bool wake_mic;

static void wake_show(unsigned page)
{
    wake_at=pc_now();
    wake_page=page;
}

static void wake_report(void)
{
    char msg[88];
    snprintf(msg,sizeof msg,"WAKE STAT %u %u %u %u %u",wake_threshold,
             call_owner?0u:(unsigned)wake_page,call_owner?0u:(unsigned)wake_mic,wake_blocks,wake_hits);
    pc_log(msg);
}

static void wake_load(void)
{
    wake_threshold=0;
    if (bk_get_env_enhance(wake_key,&wake_saved,sizeof wake_saved)==sizeof wake_saved)
        wake_threshold=wake_limit(&wake_saved);
    if (!wake_threshold) scrub(&wake_saved,sizeof wake_saved);
}

static void wake_close(void)
{
    if (wake_mic) local_mic_end();
    wake_mic=false;
    wake_note=WH_NONE;
    wake_meter=0;
    if (wk) {
        scrub(&wk->span,sizeof wk->span);
        scrub(&wk->candidate,sizeof wk->candidate);
        scrub(&wk->draft,sizeof wk->draft);
        scrub(&wk->alternate,sizeof wk->alternate);
        wk->attempt=0;
        wk->playback=false;
    }
    wake_show(WK_OFF);
}

static void wake_enter(void)
{
    wake_blocks=0;
    wake_show(wake_threshold?WK_START:WK_OFF);
}

static void wake_open(bool learn)
{
    wake_close();
    if (!wk) {
        wk=psram_malloc(sizeof *wk);
        if (wk) {
            memset(wk,0,sizeof *wk);
            wake_tables(&wk->tables);
        }
    }
    if (!wk || !frame_count || panel_bad || panel_age()>1600 || duplex_begin()) {
        wake_show(WK_FAULT);
        return;
    }
    /* This starts only the local sample conditioner. There is no encoder
     * or transport in this path. During playback we still need dual AEC. */
    uplink_start();
    wake_mic=true;
    wake_show(learn?WK_PREP1:WK_LISTEN);
    pc_log(learn?"WAKE LEARN":"WAKE LISTEN");
}

static void wake_learn(unsigned state)
{
    if (state==3) {
        wake_close();
        wake_show(WK_PAUSE);
    } else if (state==1 || state==2) wake_open(true);
}

static void wake_forget(void)
{
    if (!wake_threshold && wake_page!=WK_STORE_ERROR) {
        wake_close();
        return;
    }
    if (wake_page!=WK_CONFIRM || pc_now()-wake_at>4000) {
        wake_close();
        wake_show(WK_CONFIRM);
        return;
    }
    if (pc_now()-wake_at<300) return;
    int result=ef_del_env(wake_key);
    wake_load();
    if (result!=EF_NO_ERR || wake_threshold) {
        wake_show(WK_STORE_ERROR);
        return;
    }
    wake_show(WK_ERASED);
    pc_log("WAKE ERASED");
}

static void wake_retry(unsigned reason)
{
    wake_close();
    wake_show(reason);
    pc_log("WAKE RETRY");
}

static void wake_store(void)
{
    WakeRecord *r=&wk->draft;
    r->version=WK_VERSION;
    r->check=wake_checksum(r);
    if (!wake_limit(r)) {
        wake_retry(WK_RETRY);
        return;
    }
    bool ok;
    if (call_owner) {
        if (call_ui.request || !call_ui.training || wake_nav!=WAKE_SETUP) {
            wake_close();
            return;
        }
        ok=call_write(r,true);
    } else {
        ok=bk_set_env_enhance(wake_key,r,sizeof *r)==EF_NO_ERR &&
           bk_save_env()==EF_NO_ERR;
        wake_load();
        ok=ok && wake_threshold && !memcmp(&wake_saved,r,sizeof *r);
    }
    if (!ok) {
        wake_retry(WK_STORE_ERROR);
        return;
    }
    scrub(r,sizeof *r);
    scrub(&wk->alternate,sizeof wk->alternate);
    wake_note=WH_NONE;
    wake_show(WK_SAVED);
    if (!call_owner) {
        pc_log("WAKE SAVED");
        wake_report();
    }
}

/* Retry only the current slot. If a plausible but clipped first example
 * does not agree with the next one, keep both in RAM and accept a pair
 * only when a new example agrees with one of them. The record stays v1. */
static void wake_repeat(unsigned page,unsigned note)
{
    char msg[48];
    snprintf(msg,sizeof msg,"WAKE REPEAT %u %u %u",page==WK_SAY2?2u:1u,note,wk->attempt);
    pc_log(msg);
    if (++wk->attempt>=4) {
        wake_retry(WK_RETRY);
        wake_note=note;
        return;
    }
    memset(&wk->span,0,sizeof wk->span);
    wake_note=note;
    wake_show(page==WK_SAY1?WK_PREP1:WK_PREP2);
}

static bool wake_candidate(unsigned page)
{
    char msg[80];
    WakePrint *p=&wk->candidate;
    if (page==WK_SAY1 || page==WK_SAY2) {
        WakePrint *first=&wk->draft.sample[0];
        unsigned index=page==WK_SAY2;
        unsigned score=index?wake_distance(first,p):0;
        unsigned other=index && wk->alternate.frames?wake_distance(&wk->alternate,p):4096;
        snprintf(msg,sizeof msg,"WAKE SAMPLE %u %u %u %u",index+1,p->frames,score,other);
        pc_log(msg);
        if (p->frames<WK_TRAIN_MIN) {
            wake_repeat(page,WH_SHORT);
        } else if (!index) {
            *first=*p;
            wk->attempt=0;
            wake_note=WH_NONE;
            wake_show(WK_PREP2);
        } else if (score>WK_PAIR_LIMIT && other>WK_PAIR_LIMIT) {
            wk->alternate=*p;
            wake_repeat(page,score==4096?WH_SPEED:WH_DIFFERENT);
        } else {
            if (other<score) *first=wk->alternate;
            wk->draft.sample[1]=*p;
            wake_store();
        }
        return false;
    }
    const WakeRecord *saved=call_owner?&call_profile.phrase:&wake_saved;
    unsigned limit=call_owner?call_limit:wake_threshold;
    unsigned a=wake_distance(&saved->sample[0],p);
    unsigned b=wake_distance(&saved->sample[1],p);
    bool match=wake_accept(a,b,limit);
    snprintf(msg,sizeof msg,"WAKE %s %u %u %u %u",match?"MATCH":"MISS",
             p->frames,a,b,limit);
    pc_log(msg);
    if (match && !call_owner) wake_hits++;
    return match;
}

static bool wake_poll(unsigned state)
{
    unsigned page=wake_page, elapsed=pc_now()-wake_at;
    if (!wake_mic) {
        if ((page==WK_START && elapsed>=350) || (page==WK_CONFIRM && elapsed>4000) ||
            ((page==WK_PAUSE || page==WK_RETRY || page==WK_ERASED) && elapsed>=2600)) {
            if (wake_threshold) wake_open(false);
            else wake_show(WK_OFF);
        }
        return false;
    }
    if (panel_age()>1600 || panel_bad>=3) {
        wake_retry(WK_FAULT);
        return false;
    }
    if (page>=WK_PREP1 && page<=WK_SAY2 && state==3) {
        wake_retry(WK_PAUSE);
        return false;
    }
    int16_t pcm[WK_N];
    unsigned level=0;
    bool playback=state==3;
    if (wk->playback!=playback) {
        /* Do not compare a candidate spliced across two input paths. */
        memset(&wk->span,0,sizeof wk->span);
        if (!playback) uplink_start();
        wk->playback=playback;
    }
    int voice=playback?capture_tick(pcm,&level):uplink_tick(pcm,&level);
    if (voice<0) {
        if (voice<-1) wake_retry(WK_FAULT);
        return false;
    }
    if (!call_owner) wake_blocks++;
    unsigned last=wake_meter;
    wake_meter=level>last?level:last*3/4;
    int result=0;
    if (page==WK_PREP1 || page==WK_PREP2 || page==WK_SAVED) {
        if (elapsed>=(wake_note?1600u:1100u)) {
            wake_note=WH_NONE;
            wake_show(page==WK_PREP1?WK_SAY1:page==WK_PREP2?WK_SAY2:WK_LISTEN);
        }
    } else if (page!=WK_LISTEN && elapsed>10000 && (!wk->span.count || elapsed>13000)) {
        wake_retry(WK_RETRY);
        wake_note=WH_TIMEOUT;
    } else if (page!=WK_LISTEN || elapsed>=400) {
        bool near=voice && (!playback || capture_local());
        result=wake_feed(&wk->span,&wk->tables,pcm,near,&wk->candidate);
    }
    scrub(pcm,sizeof pcm);
    bool match=false;
    if (result>0) match=wake_candidate(page);
    else if (result<0 && page!=WK_LISTEN)
        wake_repeat(page,result==WK_LONG?WH_LONG:result==WK_WEAK?WH_WEAK:WH_SHORT);
    if (result) scrub(&wk->candidate,sizeof wk->candidate);
    return match;
}
