/* All mode changes run on the voice task. A separate decoder task owns
 * PWM from the first media packet until its final park and deinit. */
#pragma once
static bool restore_station, bt_exiting;
static uint32_t exit_at;

static void bt_done(void)
{
    wake_close();
    ui_bt=0;
    bt_exiting=false;
    if (restore_station && network.saved) {
        can_join=true;
        scan_request=3;
    }
    restore_station=false;
    pc_log("PC2 / VOICE MODE");
}

static void bt_leave(void)
{
    if (!ui_bt || bt_exiting) return;
    wake_close();
    bt_exiting=true;
    exit_at=pc_now();
    if (rm_speaker_state()) rm_speaker_toggle();
}

static void bt_poll(void)
{
    rm_speaker_poll();
    if (!ui_bt) return;
    unsigned state=rm_speaker_state();
    if (!state || state==4) {
        bt_done();
        return;
    }
    if (!bt_exiting && wake_poll(state)) bt_leave();
    if (bt_exiting && pc_now()-exit_at>2500) {
        if (rm_speaker_state()==2) rm_speaker_toggle();
        exit_at=pc_now();
    }
    ui_bt=bt_exiting?5:state;
}

static int bt_command(const char *op)
{
    if (!strcmp(op,"bt")) {
        rm_speaker_stats();
        wake_report();
        return 1;
    }
    if (!strcmp(op,"btoff")) {
        if (ui_bt && !bt_exiting) {
            bt_leave();
            bt_poll();
        }
        return 1;
    }
    if (!strcmp(op,"btlearn") || !strcmp(op,"btclear")) {
        if (ui_bt && !bt_exiting) {
            if (!strcmp(op,"btlearn")) wake_learn(rm_speaker_state());
            else wake_forget();
        }
        return 1;
    }
    if (!strcmp(op,"bton") || !strcmp(op,"btkey")) {
        if (ui_bt) return 1;
        bool in_call = speaking || listening || waiting_at;
        if ((in_call && !strcmp(op,"bton")) || network.state==NW_SCAN ||
            network.state==NW_PHONE || network.state==NW_JOIN || xz_portal_running()) {
            pc_log("PC2 / BT BUSY");
            return 1;
        }
        restore_station=network.state==NW_UP || network.state==NW_RETRY;
        /* Finish capture, park the PWM and close the voice session before
         * exposing A2DP. A late TTS packet must never re-open the speaker. */
        if (in_call) {
            close_channel(1);
            ui_text("");
        }
        network_stop();
        if (rm_speaker_toggle()) {
            bt_done();
            error_at=pc_now();
            pc_log("PC2 / BT NOT READY");
        } else {
            ui_bt=1;
            wake_enter();
        }
        return 1;
    }
    if (ui_bt && strcmp(op,"up") && strcmp(op,"down") && strcmp(op,"vol") &&
        strcmp(op,"lcd") && strcmp(op,"status")) {
        pc_log("PC2 / EXIT BT FIRST");
        return 1;
    }
    return 0;
}
