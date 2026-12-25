/* The voice worker owns the ADC and both keyword detectors. Only the
 * keyboard can request learning, switching or deleting a standby phrase. */
#pragma once
static unsigned call_last, call_next_ms;
static bool call_delay;

static void call_defer(unsigned ms)
{
    call_last=pc_now();
    call_next_ms=ms;
    call_delay=true;
}

static void call_stop(void)
{
    if (call_owner) {
        wake_close();
        call_owner=false;
    }
    call_ui.monitor=0;
    call_ui.training=0;
}

static void call_report(void)
{
    char msg[96];
    snprintf(msg,sizeof msg,"CALL STAT %u %u %u %u %u",
             (unsigned)call_ui.saved,(unsigned)call_ui.enabled,
             (unsigned)call_ui.monitor,(unsigned)call_ui.training,call_hits);
    pc_log(msg);
}

static void call_fault(unsigned notice)
{
    unsigned reason=wake_note;
    call_stop();
    call_ui.reason=reason;
    call_ui.notice=notice;
    if (notice==CN_CAPTURE || notice==CN_STORAGE) call_ui.paused=1;
}

/* Never splice buffered wake samples into a new Opus stream. Even after a
 * correct match the caller must recheck the live screen and channel. */
static bool call_poll(bool ready,bool can_train)
{
    unsigned action=atomic_exchange(&call_ui.request,0);
    if (action==CALL_CANCEL) {
        call_stop();
        call_ui.notice=CN_CANCEL;
        return false;
    }
    if (wake_nav==WAKE_SETUP && action && !call_ui.training) {
        call_stop();
        call_ui.notice=CN_NONE;
        if (action==CALL_LEARN) {
            if (!can_train) {
                call_ui.notice=CN_BUSY;
                return false;
            }
            call_owner=true;
            call_ui.training=1;
            wake_open(true);
            if (!wake_mic) call_fault(CN_CAPTURE);
        } else if (!call_limit) call_ui.notice=CN_EMPTY;
        else if (action==CALL_SWITCH) {
            bool enable=!call_ui.enabled;
            if (call_write(&call_profile.phrase,enable)) {
                call_ui.paused=0;
                call_ui.notice=enable?CN_ON:CN_OFF;
            } else call_fault(CN_STORAGE);
        } else if (action==CALL_ERASE) {
            if (call_erase()) {
                call_ui.paused=0;
                call_ui.notice=CN_ERASED;
            } else call_fault(CN_STORAGE);
        }
        call_report();
        return false;
    }
    if (call_ui.training) {
        if (wake_nav!=WAKE_SETUP || !can_train) {
            call_fault(CN_CANCEL);
            return false;
        }
        wake_poll(1);
        switch ((unsigned)wake_page) {
        case WK_SAVED:
            call_stop();
            call_ui.paused=0;
            call_ui.notice=CN_SAVED;
            pc_log("CALL SAVED");
            call_report();
            break;
        case WK_STORE_ERROR: call_fault(CN_STORAGE); break;
        case WK_RETRY: call_fault(CN_RETRY); break;
        case WK_FAULT: call_fault(CN_CAPTURE); break;
        }
        return false;
    }
    if (!ready || wake_nav!=HOME || !call_ui.enabled || !call_limit || call_ui.paused) {
        if (call_owner) call_stop();
        call_defer(850);
        return false;
    }
    if (!call_owner) {
        if (call_delay && pc_now()-call_last<call_next_ms) return false;
        call_delay=false;
        call_owner=true;
        wake_open(false);
        if (!wake_mic) {
            call_fault(CN_CAPTURE);
            return false;
        }
        call_ui.monitor=1;
        pc_log("CALL ARMED");
        return false;
    }
    bool match=wake_poll(1);
    if (!wake_mic) {
        call_fault(CN_CAPTURE);
        return false;
    }
    if (!match) return false;
    call_stop();
    call_defer(1800);
    if (wake_nav!=HOME || call_ui.request) return false;
    call_hits++;
    pc_log("CALL MATCH");
    return true;
}
