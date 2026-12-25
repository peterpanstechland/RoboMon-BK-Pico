/* Exercise transitions using a stub radio. Test rate conversion on DC data.
 * No SDK radio calls or audio output in this executable. */
#include "bt_pcm.h"
#include "prefs.h"
#include <assert.h>
#include <stdio.h>

static NetworkView network;
static unsigned ticks, ui_bt, state, saved_attempts, scan_request, error_at, disconnects;
static bool speaking, listening, waiting_at, can_join;
static unsigned closures;
static void close_channel(int notify)
{
    assert(notify && (listening || speaking || waiting_at) && !ui_bt);
    listening = speaking = waiting_at = false;
    ++closures;
}
static void ui_text(const char *s) { assert(!*s); }
static void network_stop(void)
{
    assert(!listening && !speaking && !waiting_at);
    network.state=NW_SAVED;
    ++saved_attempts;
}
static int rm_speaker_toggle(void)
{
    if (!state) { state=1; return 0; }
    if (state==4) return -1;
    ++disconnects;
    return 0;
}
#define rm_speaker_stats() ((void)0)
static unsigned rm_speaker_state(void) { return state; }
#define rm_speaker_poll() ((void)0)
#define xz_portal_running() 0
#define pc_log(str) ((void)0)
#define pc_now() ticks
static bool match, monitoring;
static void wake_enter(void) { monitoring=true; }
static void wake_close(void) { monitoring=false; }
static bool wake_poll(unsigned s) { return s && monitoring && match; }
#define wake_learn(s) ((void)(s))
#define wake_forget() ((void)0)
#define wake_report() ((void)0)
#include "bt_mode.h"

static void conversion(unsigned rate)
{
    BtPcm converter;
    assert(!bt_pcm_init(&converter, rate));
    int16_t in[256], out[128];
    for (int i=0;i<128;i++) { in[2*i]=28000; in[2*i+1]=-12000; }
    unsigned produced=0;
    for (unsigned pos=0;pos<rate;) {
        unsigned n=rate-pos>128 ? 128 : rate-pos;
        unsigned k=bt_pcm_convert(&converter,in,n,2,out);
        if (pos>128)
            for (unsigned j=0;j<k;j++) assert(out[j]==8000);
        pos+=n;
        produced+=k;
    }
    assert(produced==16000 && converter.phase==0);
    assert(!bt_pcm_convert(&converter,in,129,2,out));
    assert(!bt_pcm_convert(&converter,in,128,3,out));
    for (int i=0;i<128;i++) in[i]=-32768;
    for (int i=0;i<3;i++) {
        unsigned n=bt_pcm_convert(&converter,in,128,1,out);
        assert(n && out[n-1]==-32768);
    }
}
int main(void)
{
    BtPcm invalid;
    assert(bt_pcm_init(&invalid,8000)<0);
    conversion(16000); conversion(32000); conversion(44100); conversion(48000);
    listening=true;
    assert(bt_command("bton") && !ui_bt && !saved_attempts);
    listening=false;
    network.state=NW_PHONE;
    assert(bt_command("bton") && !ui_bt);
    network.state=NW_UP;
    network.saved=true;
    assert(bt_command("bton") && ui_bt==1 && saved_attempts==1);
    state=2; bt_poll(); assert(ui_bt==2);
    state=3; bt_poll(); assert(ui_bt==3);
    assert(bt_command("check") && bt_command("talk") && bt_command("config"));
    assert(!bt_command("vol") && !bt_command("down"));
    assert(bt_command("btoff") && ui_bt==5 && disconnects==1 && !scan_request);
    state=0; bt_poll(); assert(!ui_bt && can_join && scan_request==3);
    scan_request=0;
    network.state=NW_IDLE;
    assert(bt_command("bton") && ui_bt);
    state=0; bt_poll(); assert(!ui_bt && !scan_request);
    for (int mode = 0; mode < 3; ++mode) {
        network.state=NW_UP;
        scan_request=0;
        listening=mode==0; waiting_at=mode==1; speaking=mode==2;
        assert(bt_command("btkey") && ui_bt && !listening && !speaking && !waiting_at);
        assert(closures==(unsigned)mode+1);
        assert(bt_command("btkey") && closures==(unsigned)mode+1);
        assert(bt_command("btoff") && !scan_request);
        state=0;
        bt_poll();
        assert(!ui_bt && scan_request==3);
    }
    network.state=NW_UP;
    scan_request=0;
    assert(bt_command("btkey") && monitoring);
    state=3;
    match=true;
    bt_poll();
    assert(!monitoring && ui_bt==5 && scan_request==0);
    state=0;
    bt_poll();
    assert(!ui_bt && scan_request==3);
    puts("PASS A2DP handoff: listening, waiting, speaking and local voice return");
    puts("PASS A2DP: rate conversion, voice exclusion, disconnect, pairing timeout and rejoin");
}
