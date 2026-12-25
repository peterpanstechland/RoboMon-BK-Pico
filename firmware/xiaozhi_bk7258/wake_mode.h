/* Local only. Called exclusively from the application task in A2DP mode.
 * A physical key is required to enroll or forget a phrase. */
#pragma once
#include "wake_ui.h"
#include "wake_match.h"

typedef struct {
    WakeTables tables;
    WakeSpan span;
    WakeRecord draft;
    WakePrint candidate;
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
             (unsigned)wake_page,(unsigned)wake_mic,wake_blocks,wake_hits);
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
    if (wk) {
        scrub(&wk->span,sizeof wk->span);
        scrub(&wk->candidate,sizeof wk->candidate);
        scrub(&wk->draft,sizeof wk->draft);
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
    bool ok=bk_set_env_enhance(wake_key,r,sizeof *r)==EF_NO_ERR &&
            bk_save_env()==EF_NO_ERR;
    wake_load();
    if (!ok || !wake_threshold || memcmp(&wake_saved,r,sizeof *r)) {
        wake_retry(WK_STORE_ERROR);
        return;
    }
    scrub(r,sizeof *r);
    wake_show(WK_SAVED);
    pc_log("WAKE SAVED");
    wake_report();
}

static bool wake_candidate(unsigned page)
{
    char msg[80];
    WakePrint *p=&wk->candidate;
    if (page==WK_SAY1 || page==WK_SAY2) {
        unsigned index=page==WK_SAY2;
        wk->draft.sample[index]=*p;
        snprintf(msg,sizeof msg,"WAKE SAMPLE %u %u %u",index+1,p->frames,
                 index?wake_distance(&wk->draft.sample[0],p):0);
        pc_log(msg);
        if (!index) wake_show(WK_PREP2);
        else wake_store();
        return false;
    }
    unsigned a=wake_distance(&wake_saved.sample[0],p);
    unsigned b=wake_distance(&wake_saved.sample[1],p);
    bool match=wake_accept(a,b,wake_threshold);
    snprintf(msg,sizeof msg,"WAKE %s %u %u %u %u",match?"MATCH":"MISS",
             p->frames,a,b,wake_threshold);
    pc_log(msg);
    if (match) wake_hits++;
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
    int voice=capture_tick(pcm,&level);
    if (voice<0) {
        if (voice<-1) wake_retry(WK_FAULT);
        return false;
    }
    wake_blocks++;
    int result=0;
    if (page==WK_PREP1 || page==WK_PREP2 || page==WK_SAVED) {
        if (elapsed>=1100)
            wake_show(page==WK_PREP1?WK_SAY1:page==WK_PREP2?WK_SAY2:WK_LISTEN);
    } else if (page!=WK_LISTEN && elapsed>10000) {
        wake_retry(WK_RETRY);
    } else if (page!=WK_LISTEN || elapsed>=400) {
        bool near=voice && (state!=3 || capture_local());
        result=wake_feed(&wk->span,&wk->tables,pcm,near,&wk->candidate);
    }
    scrub(pcm,sizeof pcm);
    bool match=false;
    if (result>0) match=wake_candidate(page);
    else if (result<0 && page!=WK_LISTEN) wake_retry(WK_RETRY);
    if (result) scrub(&wk->candidate,sizeof wk->candidate);
    return match;
}
