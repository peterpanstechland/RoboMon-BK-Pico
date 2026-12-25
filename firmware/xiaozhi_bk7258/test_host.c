/* Compile with the same cJSON.c as the target. Simulate ADC frames and WS traffic. */
#define XZ_TEST
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "duplex.h"
#include "near_input.h"
#include "aes_ctr.h"
typedef int transport,beken_queue_t,OpusEncoder,OpusDecoder;
static int live,muted,frames,decoded,voice,seq,order,packets;
static unsigned energy, ui_follow;
static int inject_drop, expect_zero, prefix_next, prefix_left;
static int send_frame(const char *p,int n,int binary)
{
    if (binary) {
        assert(order==2 && n==1);
        if (inject_drop) return 1;
        packets++;
    }
    else if (strstr(p,"abort")) { assert(muted && !order); order++; }
    else if (strstr(p,"start")) { assert(order==1 && strstr(p,"manual")); order++; }
    else { assert(strstr(p,"stop")); order++; }
    return 0;
}
#define pc_ms(ms) ((void)0)
#define pc_log puts
#define pc_now() (frames*20u)
#define opus_encoder_ctl(...) ((void)0)
#define opus_decoder_ctl(...) ((void)0)
static int opus_encode(int *e,int16_t *samples,int n,unsigned char *p,int cap)
{
    assert(n==960);
    if (expect_zero) for (int i=0; i<n; ++i) assert(!samples[i]);
    if (prefix_left) {
        for (unsigned i=0;i<3;i++) {
            assert(samples[i*320]==prefix_next++);
            prefix_left--;
        }
    }
    seq++;
    return 1;
}
static int opus_decode(int *d,unsigned char *buf,int len,int16_t *out,int cap,int fec)
{ decoded++; return 960; }
int duplex_begin(void) { assert(!live); live=1; return 0; }
int duplex_active(void) { return live; }
void duplex_end(void) { live=0; }
void mute_now(void) { muted=1; }
int render_begin(void) { return 0; }
void render_end(void) {}
int render_tick(const int16_t *p) { muted=0; return 0; }
int render_play(const int16_t *p) { return render_tick(p); }
int render_hold(void) { return 0; }
int capture_tick(int16_t *p,unsigned *l)
{ assert(live); *l=energy; p[0]=++frames; return voice; }
int capture_local(void) { return voice; }
static unsigned reference,overlap,repair;
static unsigned probe_calls;
void capture_probe(void) { ++probe_calls; }
unsigned capture_onset(void) { return repair; }
unsigned capture_overlap(void) { return overlap; }
unsigned capture_reference_level(void) { return reference; }
void uplink_start(void) {}
void uplink_report(void) {}
int uplink_tick(int16_t *p,unsigned *l) { return capture_tick(p,l); }
#include "voice.c"
static void text_msg(char *s)
{
    Packet p={.type=1};
    strcpy(p.data,s);
    assert(!receive(&p));
}
static void play(int count)
{
    Packet audio={.type=2,.len=1};
    for (int i=0;i<count;i++) {
        if (pos==total) assert(!receive(&audio));
        assert(!tick());
    }
}

/* Run through the same follow-up listen and voice frames as the board.
 * Keep the duplex capture open for both replies. No audio or network I/O. */
static void follow_test(void)
{
    ui_follow=1;
    order=1;
    text_msg("{\"type\":\"hello\",\"session_id\":\"s2\"}");
    assert(!listen_now());
    for (int i=0; i<3; ++i) {
        assert(listening && !speaking && live && !waiting_at);
        int previous=packets;
        voice=1; energy=900;
        for (int f=0; f<45; ++f) assert(!tick());
        voice=0; energy=0;
        for (int f=0; f<51; ++f) assert(!tick());
        assert(listening && order==2 && packets==previous+32);
        assert(turn_stats.voiced==45 && turn_stats.sent==32 && !turn_stats.dropped);
        for (int f=0; f<9; ++f) assert(!tick());
        assert(!listening && waiting_at && order==3 && turn_stats.sent==35);
        text_msg("{\"type\":\"stt\",\"text\":\"ok\"}");
        text_msg("{\"type\":\"tts\",\"state\":\"start\"}");
        assert(speaking && !listening && turn_stats.stt==1 && turn_stats.tts==1);
        text_msg("{\"type\":\"tts\",\"state\":\"stop\"}");
        assert(draining);
        order=1;
        assert(!begin_auto_listen());
    }
    voice=1; energy=700;
    for (int f=0; f<2; ++f) assert(!tick());
    voice=0; energy=0;
    for (int f=0; f<70; ++f) assert(!tick());
    assert(listening && order==2 && turn_stats.voiced==2);
    turn_stats.sent=0;
    inject_drop=1;
    for (int f=0; f<3; ++f) assert(!tick());
    assert(!turn_stats.sent && turn_stats.dropped==1);
    inject_drop=0;
    for (int f=0; f<3; ++f) assert(!tick());
    assert(turn_stats.sent==1 && !turn_stats.consecutive);
    inject_drop=1;
    for (int f=0; f<14; ++f) assert(!tick());
    assert(tick()<0 && turn_stats.sent==1 && turn_stats.dropped==6);
    inject_drop=0;
    offline();
    assert(!live && !listening && !sid[0]);
    puts("PASS three turns, automatic follow-up, transient and persistent TX loss");
}

/* Replay the reported key path, including a response during the silent tail.
 * A delayed reply and a user cancellation must each cancel the pending stop. */
static void finish_test(void)
{
    ui_follow=1;
    order=1;
    text_msg("{\"type\":\"hello\",\"session_id\":\"s3\"}");
    assert(!listen_now());
    for (int i=0; i<5; ++i) {
        voice=1; energy=900;
        for (int f=0; f<43; ++f) assert(!tick());
        assert(!end_turn(1));
        assert(waiting_at && !listening && !speaking && order==2);
        unsigned tx=turn_stats.sent;
        expect_zero=1;
        for (int f=0; f<3; ++f) { frames++; assert(!endpoint_tick(1)); }
        assert(turn_stats.sent==tx+1);
        if (i==0) {
            for (int f=3; f<ENDPOINT_BLOCKS+2; ++f) { frames++; assert(!endpoint_tick(1)); }
            assert(order==3 && turn_stats.sent==tx+2);
        } else if (i==1) {
            text_msg("{\"type\":\"stt\",\"text\":\"ok\"}");
            assert(!endpoint_tick(1) && !endpoint_left && order==2);
        } else if (i==3) {
            assert(!endpoint_tick(0) && order==2);
            frames += 10;
            assert(!endpoint_tick(0) && order==3 && !endpoint_left && !used);
            assert(!endpoint_tick(1) && order==3 && turn_stats.sent==tx+1);
        } else if (i==4) {
            stop_audio();
            assert(!endpoint_tick(1) && !endpoint_left && !live && order==2);
            expect_zero=0;
            break;
        }
        text_msg("{\"type\":\"tts\",\"state\":\"start\"}");
        assert(!endpoint_tick(1) && !endpoint_left && !waiting_at && speaking);
        assert(order==((i==0 || i==3)?3:2));
        expect_zero=0;
        text_msg("{\"type\":\"tts\",\"state\":\"stop\"}");
        order=1;
        assert(!begin_auto_listen());
    }
    offline();
    puts("PASS explicit F1, silent tail, STT, early TTS, cancellation");
}
#ifdef XZ_BT
static void speaker_request_test(void)
{
    assert(speaker_request("进入蓝牙音箱"));
    assert(speaker_request("小智，请帮我切换到蓝牙音响模式。"));
    assert(speaker_request(" 打开 蓝牙 音箱！"));
    assert(!speaker_request("我不想进入蓝牙音箱"));
    assert(!speaker_request("怎样进入蓝牙音箱？"));
    assert(!speaker_request("进入蓝牙音箱吗"));
    assert(!speaker_request("进入蓝牙音箱？"));
    assert(!speaker_request("蓝牙音箱"));
    assert(!speaker_request("请解释“进入蓝牙音箱”"));
    assert(!speaker_request(""));
    Packet request = {.type=1};
    strcpy(request.data,"{\"type\":\"stt\",\"text\":\"进入蓝牙音箱。\"}");
    text_msg("{\"type\":\"hello\",\"session_id\":\"s4\"}");
    assert(!receive(&request)); /* no active turn */
    order=1;
    assert(!listen_now());
    assert(!receive(&request)); /* no microphone packet yet */
    voice=1; energy=700;
    for (unsigned i=0; i<6; ++i) assert(!tick());
    unsigned before = turn_stats.stt;
    text_msg("{\"type\":\"stt\",\"session_id\":\"old\",\"text\":\"进入蓝牙音箱。\"}");
    assert(turn_stats.stt == before);
    text_msg("{\"type\":\"stt\",\"text\":\"不要进入蓝牙音箱\"}");
    text_msg("{\"type\":\"tts\",\"state\":\"sentence_start\",\"text\":\"进入蓝牙音箱\"}");
    assert(receive(&request)==RX_ENTER_SPEAKER);
    assert(!end_turn(1) && waiting_at);
    assert(receive(&request)==RX_ENTER_SPEAKER);
    offline();
    assert(!receive(&request));
    puts("PASS speaker request: STT, session, punctuation, exclusions and stale messages");
}
#endif

static void near_test(void)
{
    NearInput input;
    near_start(&input);
    int16_t pcm_in[N]={0};
    unsigned level=0;
    for (unsigned i=0;i<8;i++) {
        near_select(&input,6,200);
        assert(!near_condition(&input,pcm_in,N,&level));
    }
    assert(near_select(&input,900,10)==1);
    for (unsigned i=0;i<N;i++) pcm_in[i]=i%2?220:-220;
    assert(near_condition(&input,pcm_in,N,&level) && level>800);
    for (unsigned i=0;i<N;i++) pcm_in[i]=i%2?32767:-32768;
    assert(near_condition(&input,pcm_in,N,&level) && input.limited);
    for (unsigned i=0;i<N;i++) assert(pcm_in[i]>=-30720 && pcm_in[i]<=30720);
    near_start(&input);
    assert(!near_select(&input,260,220));
    puts("PASS stable mic selection, quiet frames, near speech, limiter");
}

static void missed_turn_test(void)
{
    connected=1;
    ui_follow=1;
    order=1;
    text_msg("{\"type\":\"hello\",\"session_id\":\"s8\"}");
    assert(!listen_now());
    for (unsigned i=0;i<2;i++) {
        energy=800; voice=1;
        for (unsigned j=0;j<17;j++) assert(!tick());
        energy=0; voice=0;
        for (unsigned j=0;j<60;j++) assert(!tick());
        assert(order==3 && waiting_at && !listening && live);
        frames+=500;
        assert(!wait_expired());
        frames++;
        connected=0;
        assert(wait_expired()==2);
        connected=1;
        ui_follow=0;
        assert(wait_expired()==2);
        ui_follow=1;
        int before=packets;
        order=1;
        if (!i) {
            assert(wait_expired()==1 && live && listening && ui_retry);
            assert(!turn_stats.sent && order==2);
        } else assert(wait_expired()==2 && !listening && order==1);
        assert(packets==before);
    }
    text_msg("{\"type\":\"stt\",\"text\":\"question\"}");
    assert(!wait_expired());
    text_msg("{\"type\":\"tts\",\"state\":\"start\",\"session_id\":\"old\"}");
    assert(!speaking && waiting_at);
    text_msg("{\"type\":\"tts\",\"state\":\"start\"}");
    text_msg("{\"type\":\"tts\",\"state\":\"sentence_start\",\"text\":\"reply\"}");
    assert(speaking && !ui_retry && !retry_used && !strcmp(test_caption,"question"));
    frames+=120;
    text_msg("{\"type\":\"tts\",\"state\":\"sentence_start\",\"text\":\"reply\"}");
    assert(!strcmp(test_caption,"reply"));
    offline();
    connected=0;
    assert(!wait_expired() && !live);
    puts("PASS missed recognition, one retry, no replay, reply deadline and transcript");
}

static void face_test(void)
{
    text_msg("{\"type\":\"hello\",\"session_id\":\"face-test\"}");
    text_msg("{\"type\":\"llm\",\"emotion\":\"angry\"}");
    assert(ui_emotion==FACE_NEUTRAL);
    waiting_at=1;
    text_msg("{\"type\":\"llm\",\"emotion\":\"happy\",\"text\":\"😀\"}");
    assert(ui_emotion==FACE_HAPPY);
    assert(!duplex_begin());
    text_msg("{\"type\":\"tts\",\"state\":\"start\"}");
    assert(ui_emotion==FACE_HAPPY);
    text_msg("{\"type\":\"llm\",\"session_id\":\"old\",\"emotion\":\"sad\"}");
    assert(ui_emotion==FACE_HAPPY);
    text_msg("{\"type\":\"llm\",\"text\":\"😎\"}");
    assert(ui_emotion==FACE_COOL);
    text_msg("{\"type\":\"llm\",\"text\":\"love\"}");
    text_msg("{\"type\":\"llm\",\"text\":\"开心\"}");
    text_msg("{\"type\":\"llm\",\"text\":\"😊 hello\"}");
    text_msg("{\"type\":\"llm\",\"emotion\":12}");
    assert(ui_emotion==FACE_COOL);
    text_msg("{\"type\":\"tts\",\"state\":\"sentence_start\",\"emotion\":\"Angry\",\"text\":\"one\"}");
    assert(ui_emotion==FACE_ANGRY && !strcmp(test_caption,"one"));
    for (int i=0;i<FACE_COUNT;i++) {
        char msg[96];
        snprintf(msg,sizeof msg,"{\"type\":\"llm\",\"emotion\":\"%s\"}",face_names[i]);
        text_msg(msg);
        assert(ui_emotion==(unsigned)i && !strcmp(test_caption,"one"));
    }
    text_msg("{\"type\":\"llm\",\"emotion\":\"unknown\"}");
    assert(ui_emotion==FACE_NEUTRAL);
    text_msg("{\"type\":\"llm\",\"session_id\":\"face-test\",\"emotion\":\"love\"}");
    assert(ui_emotion==FACE_LOVING);
    offline();
    assert(ui_emotion==FACE_NEUTRAL);
    text_msg("{\"type\":\"hello\",\"session_id\":\"other\"}");
    waiting_at=1;
    text_msg("{\"type\":\"llm\",\"emotion\":\"laughing\"}");
    text_msg("{\"type\":\"tts\",\"state\":\"start\"}");
    assert(speaking && ui_emotion==FACE_LAUGHING);
    offline();
    assert(ui_emotion==FACE_NEUTRAL);
    puts("PASS expressions, caption isolation, stale session, invalid type and reset");
}

int main(void)
{
    assert(!xz_aes_selftest());
    face_test();
    text_msg("{\"type\":\"hello\",\"session_id\":\"s1\"}");
    text_msg("{\"type\":\"stt\",\"text\":\"你好小智\"}");
    assert(!strcmp(test_caption,"你好小智"));
    text_msg("{\"type\":\"tts\",\"state\":\"start\"}");
    text_msg("{\"type\":\"tts\",\"state\":\"sentence_start\",\"text\":\"你好\"}");
    assert(!strcmp(test_caption,"你好"));
    text_msg("{\"type\":\"llm\",\"emotion\":\"surprised\"}");
    assert(ui_emotion==FACE_SURPRISED);
    /* A loud reply can pass the AEC voice threshold for several blocks,
     * including a syllable tail. It must not send an abort or open upload. */
    ui_volume=25;
    voice=1; energy=2400;
    play(20); /* PWM has not started yet. */
    for (unsigned i=0;i<10;i++) {
        reference=7200;
        play(15);
        reference=0;
        play(12); /* 240 ms inter-word gaps, even with residual echo. */
        assert(speaking && !listening && !order && !packets);
    }
    /* Strong double-talk votes may still interrupt continuous output.
     * Only confirmed frames count toward the short-command endpoint. */
    reference=7400;
    repair=2;
    play(70);
    overlap=2;
    voice=0;
    energy=0;
    play(4);
    assert(speaking && !order && !packets);
    expect_zero=1;
    play(1);
    assert(listening && !speaking && muted && turn_stats.voiced==5 && !packets);
    assert(valid==75 && probe_calls && ui_emotion==FACE_NEUTRAL);
    repair=0;
    prefix_next=frames-74;
    overlap=reference=0;
    ui_follow=1;
    unsigned last_send=0;
    for (unsigned i=0;i<100 && listening;i++) {
        if (i==9) {
            assert(packets==3 && valid==84 && !warmup);
            expect_zero=0;
            prefix_left=111; /* All 75 old blocks plus 720 ms of new input. */
        }
        if (i==18) assert(packets==6 && valid==84 && !paced);
        int old=packets;
        assert(!tick());
        assert(packets-old<=1);
        if (packets>old) {
            assert(i-last_send>=2);
            last_send=i;
        }
        assert(valid<PRE);
    }
    assert(!prefix_left && !valid && packets==40);
    assert(!listening && waiting_at && order==3);
    offline();
    ui_follow=order=packets=seq=muted=0;
    text_msg("{\"type\":\"hello\",\"session_id\":\"s1\"}");
    text_msg("{\"type\":\"tts\",\"state\":\"start\"}");
    puts("PASS overlap during loud reply, clean pre-roll and short interruption endpoint");
    probe_calls=0;
    ui_volume=12;
    gate=(Gate){0};
    voice=1; energy=900; play(8);
    energy=20; play(10);
    energy=900; play(3);
    voice=0; play(1);
    assert(speaking && !order);
    voice=1; play(4);
    assert(listening && !speaking && live && muted && order==2 && !packets && valid==26);
    assert(!*test_caption && !probe_calls);
    int last=decoded;
    Packet stale={.type=2,.len=1};
    assert(!receive(&stale) && last==decoded);
    text_msg("{\"type\":\"tts\",\"state\":\"stop\"}");
    assert(listening && live);
    voice=0;
    for (int i=0;i<75 && listening;i++) assert(!tick());
    assert(order==3 && live && !listening);
    text_msg("{\"type\":\"tts\",\"state\":\"start\"}");
    assert(live);
    muted=0;
    assert(!tick() && !muted);
    head=9; offline();
    assert(!live && !sid[0] && tail==head && !speaking);
    near_test();
    missed_turn_test();
    follow_test();
    finish_test();
#ifdef XZ_BT
    speaker_request_test();
#endif
    puts("PASS");
}
