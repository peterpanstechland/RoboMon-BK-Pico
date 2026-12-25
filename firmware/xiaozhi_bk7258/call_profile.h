/* The standby phrase and its opt-in flag are one independent EasyFlash
 * record. Never interpret a Bluetooth exit phrase as permission to talk. */
#pragma once
#include "wake_ui.h"
#include "wake_match.h"

typedef struct {
    WakeRecord phrase;
    uint8_t enabled, inverse;
} CallProfile;
static const char call_key[]="xz_call_v1";
static CallProfile call_profile;
static unsigned call_limit, call_hits;
static bool call_owner;

static void call_load(void)
{
    CallProfile *p=&call_profile;
    call_limit=0;
    if (bk_get_env_enhance(call_key,p,sizeof *p)==sizeof *p &&
        p->enabled<=1 && (p->enabled^p->inverse)==255)
        call_limit=wake_limit(&p->phrase);
    if (!call_limit) scrub(p,sizeof *p);
    call_ui.saved=call_limit!=0;
    call_ui.enabled=call_limit && p->enabled;
}

static bool call_write(const WakeRecord *phrase,bool enabled)
{
    if (!wake_limit(phrase)) return false;
    CallProfile next={*phrase,(uint8_t)enabled,(uint8_t)(enabled?254:255)};
    bool ok=bk_set_env_enhance(call_key,&next,sizeof next)==EF_NO_ERR &&
            bk_save_env()==EF_NO_ERR;
    call_load();
    ok=ok && call_limit && !memcmp(&call_profile,&next,sizeof next);
    scrub(&next,sizeof next);
    if (!ok) call_ui.paused=1;
    return ok;
}

static bool call_erase(void)
{
    int rc=ef_del_env(call_key);
    call_load();
    if (rc!=EF_NO_ERR || call_limit) {
        call_ui.paused=1;
        return false;
    }
    return true;
}
