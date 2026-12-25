#ifndef XZ_TEST
#include "port.inc"
#include "bk_private/bk_cli.h"
#include <modules/wifi.h>
#include <modules/opus.h>
#include <modules/pm.h>
#include <components/system.h>
/* The BK7258 ROM/CP records both reasons before clearing the PMU bits.
 * The AP SDK implements these accessors but omits them from system.h. */
extern uint32_t bk_misc_get_cp_reset_reason(void);
extern uint32_t bk_misc_get_ap_reset_reason(void);
#include <bk_websocket_client.h>
#include "bk_ef.h"
#include "portal.h"
#include "pc_mic.h"
#include "pc_speaker.h"
#include "pc_voice_gain.h"
#include "playback_gain.h"
#include <components/netif.h>
#include <components/webclient.h>
#include <driver/trng.h>
extern void bk_webclient_set_timeout(int timeout_sec);
#endif
#include <cJSON.h>
#include <stdatomic.h>
#include "duplex.h"
#include "gate.h"
#include "emotion.h"
/* Voice owns the message lifetime. Publish only a small value to the LCD. */
static _Atomic unsigned ui_emotion;
#ifdef XZ_BT
#include "speaker_request.h"
enum { RX_ENTER_SPEAKER = 1 };
#endif

enum { MTU=1536, Q=96, LOOKBACK=75, GUARD=9, PRE=LOOKBACK+GUARD+2, HOLD_N=8, HOLD_CAP=1280 };
typedef struct { unsigned len,type; uint32_t seq; char data[MTU+1]; } Packet;
typedef struct { char op[12],param[160],key[64]; } Command;
static Packet *queue;
static _Atomic unsigned head,tail;
static _Atomic int connected,overflow,sending,busy;
static beken_queue_t commands;
static transport ws;
static OpusEncoder *enc;
static OpusDecoder *dec;
static char sid[96];
/* Up to 1.5 s of mono pre-roll, plus 180 ms to let listen-start reach
 * the service before the first speech packet. Never block the ADC. */
static uint8_t onset[PRE];
static unsigned warmup, paced, catching_up;
#ifdef XZ_TEST
static int16_t history[PRE][N];
#else
static int16_t (*history)[N];
#endif
static int16_t pcm[6*N],up[3*N];
static struct { unsigned len; uint32_t seq; uint8_t data[HOLD_CAP]; } holdq[HOLD_N];
static unsigned cursor,valid,used,pos,total,threshold=180,started,silence;
static unsigned hold_h,hold_t,play_seq,drain_at;
static int speaking,listening,heard,draining,primed,conceal,decoded_since_reset,hold_dropped,down_rate=16000;
static void hold_clear(int reset_seq);
static Gate gate;
/* An explicit finish in auto mode stops the live microphone upload immediately.
 * Let the server see the endpoint before the independent MQTT stop can overtake
 * the last UDP packets. Keep polling incoming replies throughout. */
/* Give the final UDP packet a short head start. Do not wait for an ADC
 * frame count alone: a slow worker must not turn this into a multi-second wait. */
enum { ENDPOINT_BLOCKS = 6, ENDPOINT_LIMIT_MS = 180 };
static unsigned endpoint_left, stt_at, retry_used;
static unsigned health_at, played_packets;
static _Atomic unsigned ui_retry;

static void voice_health(void)
{
#ifndef XZ_TEST
    char line[128];
    snprintf(line,sizeof line,"HEALTH %u %u %u %u %u %u %u %u",pc_now(),
             (unsigned)bk_misc_get_ap_reset_reason(),(unsigned)bk_misc_get_cp_reset_reason(),
             (unsigned)rtos_get_free_heap_size(),(unsigned)rtos_get_minimum_free_heap_size(),
             (unsigned)rtos_get_psram_free_heap_size(),
             (unsigned)rtos_get_psram_minimum_free_heap_size(),played_packets);
    pc_log(line);
    health_at=pc_now();
#endif
}
/* Owned by the voice worker. No transcript, audio bytes or network identifiers. */
static struct {
    unsigned turn, captured, voiced, peak, sent, dropped, consecutive, stt, tts;
    unsigned begin_ms, cap_ms, enc_ms, tx_ms, max_enc_ms;
} turn_stats;
static void turn_report(const char *phase)
{
    char line[144];
    snprintf(line, sizeof line,
             "TURN %u %s ADC %u VAD %u PEAK %u TX %u DROP %u STT %u TTS %u",
             turn_stats.turn, phase, turn_stats.captured, turn_stats.voiced,
             turn_stats.peak, turn_stats.sent, turn_stats.dropped,
             turn_stats.stt, turn_stats.tts);
    pc_log(line);
    if (turn_stats.turn) {
        snprintf(line, sizeof line,
                 "COST %u MS %u CAP %u ENC %u MAX %u SEND %u",
                 turn_stats.turn, pc_now() - turn_stats.begin_ms,
                 turn_stats.cap_ms, turn_stats.enc_ms,
                 turn_stats.max_enc_ms, turn_stats.tx_ms);
        pc_log(line);
    }
}
static void turn_begin(const char *phase)
{
    ui_emotion=FACE_NEUTRAL;
    unsigned next = turn_stats.turn + 1;
    memset(&turn_stats, 0, sizeof turn_stats);
    turn_stats.turn = next;
    turn_stats.begin_ms = pc_now();
    endpoint_left = warmup = paced = catching_up = 0;
    uplink_start();
    stt_at=0;
    played_packets=0;
    turn_report(phase);
    voice_health();
}
#ifndef XZ_TEST
static bool conversation;
static int talk_pending, channel_idle, probe_channel;
static unsigned hello_at;
static unsigned panel_test_at, panel_initial_frames, panel_initial_errors;
static void close_channel(int notify);
#ifdef XZ_BT
static void call_stop(void);
#endif
#endif

#ifdef XZ_TEST
static unsigned waiting_at,ui_level,ui_volume=12;
static char test_caption[384];
static void ui_text(const char *s){snprintf(test_caption,sizeof test_caption,"%s",s);}
#else
#include "display.h"
#endif

#ifndef XZ_TEST
static void event(void *arg,char *base,int32_t id,void *data)
{
    if (id==WEBSOCKET_EVENT_CONNECTED) {
        connected=1;
    } else if (id==WEBSOCKET_EVENT_DISCONNECTED || id==WEBSOCKET_EVENT_CLOSED) {
        connected=0;
        if (id==WEBSOCKET_EVENT_CLOSED) {
            /* The SDK releases the client immediately after this callback. */
            while (sending) pc_ms(1);
            busy=0;
        }
    } else if (id==WEBSOCKET_EVENT_DATA) {
        bk_websocket_event_data_t *e=data;
        if (e->op_code!=1 && e->op_code!=2) return;
        unsigned h=head;
        if (e->data_len<=0 || e->data_len>MTU || e->payload_len!=e->data_len || h-tail>=Q) {
            overflow=1;
            return;
        }
        Packet *p=queue+h%Q;
        p->len=e->data_len;
        p->type=e->op_code;
        p->seq=0;
        memcpy(p->data,e->data_ptr,p->len);
        p->data[p->len]=0;
        head=h+1;
    }
}
#include "mqtt_udp.h"
static int send_frame(const char *p,int n,int binary)
{
    sending=1;
    int sent=-1;
    if (xz_mqtt_up()) sent=binary?xz_udp_send(p,n):xz_mqtt_publish(p,n);
    else if (connected) sent=binary?websocket_client_send_binary(ws,p,n,300):
                                    websocket_client_send_text(ws,p,n,300);
    sending=0;
    /* A zero-byte result is a nonblocking UDP drop, never an accepted frame. */
    if (binary && sent == 0 && xz_mqtt_up()) return 1;
    return sent==n?0:-1;
}
#endif
static int control(const char *body)
{
    char s[256];
    int n=snprintf(s,sizeof s,"{\"session_id\":\"%s\",%s}",sid,body);
    return n>0 && n<(int)sizeof s?send_frame(s,n,0):-1;
}
static void stop_audio(void)
{
    ui_emotion=FACE_NEUTRAL;
    endpoint_left=0;
    waiting_at=ui_level=0;
    stt_at=retry_used=ui_retry=0;
#if defined(XZ_BT) && !defined(XZ_TEST)
    call_stop();
#endif
    duplex_end();
#ifndef XZ_TEST
    ui_left = ui_right = 0;
    pc_mic_clear(history, PRE*sizeof *history);
    pc_mic_clear(up, sizeof up);
#endif
    speaking=listening=heard=draining=primed=0;
    drain_at=0;
    pos=total=valid=used=cursor=warmup=paced=catching_up=0;
}
#ifndef XZ_TEST
/* The MQTT control connection outlives each audio channel. Only a user
 * request opens the microphone. A diagnostic hello never enters listen. */
static void close_channel(int notify)
{
    talk_pending = probe_channel = conversation = false;
    hello_at = 0;
    stop_audio();
    hold_clear(1);
    if (xz_mqtt_up()) {
        int failed = notify && sid[0] && control("\"type\":\"goodbye\"");
        udp_close();
        sid[0] = 0;
        if (failed) xz_mqtt_stop();
        channel_idle = xz_mqtt_up();
        pc_log("CHANNEL / CLOSED");
    } else if (notify && sid[0]) {
        control("\"type\":\"abort\"");
    }
}
#endif

static int listen_now(void)
{
    if (!sid[0] || listening) return -1;
    int cut=speaking;
    if (cut) {
        /* Near-end speech, not a wake word. Do not submit a synthetic
         * wake-word event when switching to the new listener. */
        mute_now();
        speaking=draining=primed=0;
        drain_at=0;
        pos=total=0;
        hold_clear(0);
        if (control("\"type\":\"abort\"")) return -1;
    } else if (duplex_begin()) {
        pc_log("LISTEN / MIC FAIL");
        return -1;
    }
    if (control("\"type\":\"listen\",\"state\":\"start\",\"mode\":\"manual\"")) {
        pc_log("LISTEN / SEND FAIL");
        return -1;
    }
    listening=1;
#ifndef XZ_TEST
    conversation = true;
#endif
    waiting_at=0;
    ui_text("");
    heard=cut;
    if (!cut) valid=cursor=0;
    started=pc_now();
    silence=used=0;
    opus_encoder_ctl(enc,OPUS_RESET_STATE);
    ui_retry=retry_used=0;
    turn_begin(cut ? "BARGE" : "KEY");
    pc_log(cut?"BARGE-IN":"LISTEN");
    return 0;
}
static int encode(const int16_t *frame)
{
    memcpy(up+used*N,frame,2*N);
    if (++used<3) return 0;
    used=0;
    unsigned char packet[512];
    unsigned t = pc_now();
    int n=opus_encode(enc,up,3*N,packet,sizeof packet);
    unsigned elapsed = pc_now() - t;
    turn_stats.enc_ms += elapsed;
    if (elapsed > turn_stats.max_enc_ms) turn_stats.max_enc_ms = elapsed;
    if (n<=0) return -1;
    t = pc_now();
    int rc = send_frame((char *)packet, n, 1);
    turn_stats.tx_ms += pc_now() - t;
    if (rc == 0) {
        turn_stats.sent++;
        turn_stats.consecutive = 0;
        return 0;
    }
    turn_stats.dropped++;
    /* Do not stall a real-time stream on one late packet. If no packet
     * gets through for five frames, make the next turn use a fresh link. */
    if (rc > 0 && ++turn_stats.consecutive < 5) return 0;
    turn_report("TX_FAIL");
#ifndef XZ_TEST
    if (xz_mqtt_up()) xz_mqtt_stop();
#endif
    return -1;
}
/* A short energy peak alone can be speaker leakage. Preserve the
 * previous 600 ms of echo-cancelled context, looking back farther for a
 * pair of credible onsets. Include a 160 ms lead for weak consonants. */
static void select_prefix(void)
{
    unsigned keep=valid<30?valid:30;
    unsigned hits=0;
    for (unsigned i=valid;i>0;i--) {
        hits=((hits<<1)|(onset[(cursor+PRE-i)%PRE]!=0))&31u;
        if (__builtin_popcount(hits)>=2) {
            unsigned lead=i+12<valid?i+12:valid;
            if (lead>keep) keep=lead;
            break;
        }
    }
    unsigned repaired=0;
    valid=keep;
    warmup=GUARD;
    /* Send the first 180 ms at normal Opus cadence. A 3x burst right
     * after abort puts the entire first word into a very short interval. */
    paced=9;
    catching_up=1;
    unsigned strong=0,weak=0,near=0;
    for (unsigned i=valid;i;i--) {
        unsigned j=(cursor+PRE-i)%PRE;
        repaired+=onset[j]==2;
        near+=onset[j]!=0;
        unsigned sum=0;
        for (unsigned k=0;k<N;k++) {
            int sample=history[j][k];
            sum+=(unsigned)(sample<0?-sample:sample);
        }
        if (sum>=180*N) strong++;
        else if (sum>=32*N) weak++;
    }
    char line[52];
    snprintf(line,sizeof line,"DT PCM %u %u %u",near,strong,weak);
    pc_log(line);
    snprintf(line,sizeof line,"DT HEAD %u %u",valid,repaired);
    pc_log(line);
}

/* Drain at most one 60 ms packet per live ADC tick. Encoding the whole
 * prefix in a burst would overflow the two-block microphone reader. */
static int send_queued(void)
{
    do {
        if (encode(history[(cursor+PRE-valid)%PRE])) return -1;
        --valid;
    } while (valid && used);
    return 0;
}

static int end_turn(int button)
{
    static const int16_t zeros[N];
    warmup=paced=catching_up=0;
    while (valid) if (send_queued()) return -1;
    while (used) if (encode(zeros)) return -1;
    /* Leave the mic open. Closing it here and opening it again for the
     * reply is what froze the screen on 等待小智回复. */
    listening=0;
    heard=used=silence=0;
    /* The amp must be quiet before the server is asked for the reply.
     * A held PWM sample from the previous sentence was still in the mic. */
    render_end();
    ui_level=0;
#ifndef XZ_TEST
    ui_left=ui_right=0;
#endif
    waiting_at=pc_now();
    uplink_report();
    pc_log("WAIT TTS");
    if (turn_stats.stt) return 0;
    if (button && ui_follow && turn_stats.sent) {
        endpoint_left = ENDPOINT_BLOCKS;
        turn_report("FINISH");
        return 0;
    }
    turn_report("STOP");
    return control("\"type\":\"listen\",\"state\":\"stop\"");
}

/* Check the deadline even when there is no fresh 20 ms capture block.
 * Never repeat a microphone packet, nor issue a stop after a reply started. */
static int endpoint_tick(int ready)
{
    static const int16_t zero[N];
    if (!endpoint_left || !waiting_at || speaking || listening) return 0;
    if (turn_stats.stt) {
        endpoint_left = 0;
        used = 0;
        return 0;
    }
    if (pc_now() - waiting_at < ENDPOINT_LIMIT_MS) {
        if (!ready) return 0;
        if (encode(zero)) return -1;
        if (--endpoint_left && pc_now() - waiting_at < ENDPOINT_LIMIT_MS) return 0;
    }
    endpoint_left = used = 0;
    turn_report("STOP");
    return control("\"type\":\"listen\",\"state\":\"stop\"");
}
static int tick(void)
{
    unsigned level;
    int16_t *frame=history[cursor];
    unsigned capture_start = pc_now();
    int speech=listening?uplink_tick(frame,&level):capture_tick(frame,&level);
    if (listening) turn_stats.cap_ms += pc_now() - capture_start;
    if (speech < -1) return -1;
    if (speech < 0) return 0;
#ifndef XZ_TEST
    ui_left = mic_level(0);
    ui_right = mic_level(1);
#endif
    /* During TTS only playback peaks drive the face, never the mic echo. */
    if (!speaking) ui_level=level;
    if (speaking) onset[cursor]=(uint8_t)capture_onset();
    cursor=(cursor+1)%PRE;
    if (valid<LOOKBACK || listening) valid++;
    if (speaking) {
        /* Prefill ticks keep the mic ring moving, but they must not age the
         * barge gate: that grace belongs to the start of real audio.
         * Playback is fed from the main loop, not from this mic tick. */
        if (primed && interrupt_reply(&gate,speech && capture_local(),level,threshold,
                                      ui_volume,capture_reference_level(),capture_overlap())) {
            unsigned overlap=gate.confirmed;
            if (listen_now()) return -1;
            /* Count only confirmed pre-roll votes. A short "stop" may
             * finish before the first post-cut ADC frame arrives. */
            if (overlap) {
                turn_stats.voiced=overlap;
                pc_log("DT CUT");
            }
            select_prefix();
        } else if (primed && ui_volume>12 && barge_get()<=1) {
            capture_probe();
        }
    } else if (listening) {
        turn_stats.captured++;
        if (speech && level >= threshold) turn_stats.voiced++;
        if (level > turn_stats.peak) turn_stats.peak = level;
        if (warmup) {
            static const int16_t zero[N];
            if (encode(zero)) return -1;
            --warmup;
        } else if (paced) {
            /* Consume one sample block for every block acquired. This
             * holds the FIFO at <= LOOKBACK+GUARD even at full length. */
            if (encode(history[(cursor+PRE-valid)%PRE])) return -1;
            valid--;
            paced--;
        } else if (catching_up) {
            /* Reserve two slots for the next two inputs. Do not encode
             * another 60 ms packet immediately after the paced prefix. */
            if (!(turn_stats.captured & 1u) && send_queued()) return -1;
            if (!valid) catching_up=0;
        } else if (send_queued()) return -1;
        if (turn_stats.captured == 50 || turn_stats.captured % 250 == 0)
            turn_report("LIVE");
        if (speech && level>=threshold) { heard=1; silence=0; }
        else silence++;
        /* Every turn uses protocol manual stop. F1 may submit early, or the
         * local endpoint submits after a pause. Do not let a lone echo
         * or click finish a continuous turn before the next question. */
        unsigned quiet_blocks = ui_follow ? 60 : 35;
        unsigned max_ms = ui_follow ? 60000 : 15000;
        if (heard && (!ui_follow || turn_stats.voiced >= 5) && silence>=quiet_blocks) {
            /* Never flush a large burst or truncate speech on automatic
             * stop. Keep polling until all outstanding blocks are trailing
             * silence and at least 700 ms of that silence has been sent. */
            if (!catching_up || valid+35+used<=silence) {
                if (catching_up) valid=0;
                return end_turn(0);
            }
        }
        if (pc_now()-started>max_ms) return end_turn(0);
    }
    return 0;
}
static int feed_speaker(void)
{
    if (!speaking || !primed) return 0;
    if (pos<total) {
        int paced=render_play(pcm+pos);
        if (paced<0) return -1;
        if (paced>0) return 0;
        unsigned peak=0;
        for (int i=0;i<N;i++) {
            int a=pcm[pos+i];
            if (a<0) a=-a;
            if ((unsigned)a>peak) peak=a;
        }
        ui_level=peak;
        pos+=N;
        return 0;
    }
    if (!draining && render_hold()) return -1;
    return 0;
}
static const char *field(cJSON *o,const char *name)
{
    cJSON *v=cJSON_GetObjectItemCaseSensitive(o,name);
    return cJSON_IsString(v)?v->valuestring:"";
}
static void hold_clear(int reset_seq)
{
    hold_h=hold_t=0;
    conceal=hold_dropped=0;
    if (reset_seq) play_seq=0;
}
static int hold_count(void) { return (int)(hold_h-hold_t); }
static void hold_push(const Packet *p)
{
    if (!p->len || p->len>HOLD_CAP || hold_h-hold_t>=HOLD_N) {
        if (!hold_dropped) { hold_dropped=1; pc_log("AUDIO / HOLD"); }
        return;
    }
    holdq[hold_h%HOLD_N].len=p->len;
    holdq[hold_h%HOLD_N].seq=p->seq;
    memcpy(holdq[hold_h%HOLD_N].data,p->data,p->len);
    hold_h++;
}
static int decode_opus(const unsigned char *data,int len)
{
    static int16_t hi[1920];
    int wide=down_rate==24000;
    int n=opus_decode(dec,(unsigned char *)data,len,wide?hi:pcm,wide?1920:6*N,0);
    if (n<=0) return -1;
    if (data) { decoded_since_reset=1; played_packets++; }
    if (wide) {
        if (n%3) n-=n%3;
        int m=n*2/3;
        if (m<=0 || m%N || m>6*N) return -1;
        /* 24 kHz to 16 kHz, linear at 3:2. Even outputs sit on a source
         * sample. Odd outputs sit halfway between the next pair. */
        for (int i=0;i<m;i++) {
            int s=i*3/2,a=hi[s],b=s+1<n?hi[s+1]:a;
            pcm[i]=(int16_t)(a+((b-a)*((i*3)&1))/2);
        }
        n=m;
    } else if (n%N) return -1;
    pos=0;
    total=n;
    return 0;
}
/* Missing UDP frames are concealed before the late packet is decoded.
 * Doing it at arrival time would run PLC ahead of audio still in the hold. */
static int hold_take(void)
{
    if (conceal) { conceal--; return decode_opus(NULL,0); }
    if (hold_t==hold_h) return 0;
    if (decoded_since_reset && holdq[hold_t%HOLD_N].seq && play_seq &&
        holdq[hold_t%HOLD_N].seq>play_seq+1) {
        unsigned gap=holdq[hold_t%HOLD_N].seq-play_seq-1;
        if (gap && gap<=3) {
            conceal=(int)gap-1;
            play_seq+=gap;
            return decode_opus(NULL,0);
        }
    }
    if (holdq[hold_t%HOLD_N].seq) play_seq=holdq[hold_t%HOLD_N].seq;
    {
        unsigned len=holdq[hold_t%HOLD_N].len;
        uint8_t *data=holdq[hold_t%HOLD_N].data;
        hold_t++;
        return decode_opus(data,(int)len);
    }
}
static int begin_auto_listen(void)
{
    mute_now();
    render_end();
    hold_clear(0);
    speaking=draining=primed=0;
    drain_at=0;
    pos=total=valid=cursor=0;
    gate=(Gate){0};
    opus_encoder_ctl(enc,OPUS_RESET_STATE);
    if (!sid[0] || control("\"type\":\"listen\",\"state\":\"start\",\"mode\":\"manual\"")) return -1;
    listening=1;
#ifndef XZ_TEST
    conversation = true;
#endif
    waiting_at=0;
    ui_text("");
    heard=0;
    started=pc_now();
    silence=used=0;
    turn_begin("AUTO");
    pc_log("LISTEN");
    return 0;
}
/* Only an existing continuous conversation can retry. Reuse the open
 * channel once, without resending audio, reopening a closed channel or
 * mistaking a slow reply with valid STT for a missed utterance. */
static int wait_expired(void)
{
    if (!waiting_at || speaking || listening ||
        pc_now()-waiting_at <= (turn_stats.stt ? 30000u : 10000u)) return 0;
    turn_report("TIMEOUT");
    if (ui_follow && !retry_used && !turn_stats.stt && turn_stats.sent &&
        turn_stats.voiced && sid[0] && connected && duplex_active()) {
        retry_used=1;
        if (begin_auto_listen()) return -1;
        ui_retry=1;
        pc_log("WAIT / RETRY");
        return 1;
    }
    return 2;
}

/* Both transports deliver the original control object to receive(). */
static void accept_face(cJSON *j, int allow_text)
{
    const char *tag=field(j,"emotion");
    int face=face_lookup(tag);
    if (face<0 && allow_text) {
        const char *emoji=field(j,"text");
        /* Only an isolated emoji can stand in for a missing emotion.
         * Ordinary words like "love" or "开心" are not control messages. */
        if ((unsigned char)*emoji>=0xf0 || !strcmp(emoji,"❤️"))
            face=face_lookup(emoji);
    }
    if (face<0 && !*tag) return;
    ui_emotion=face<0?FACE_NEUTRAL:(unsigned)face;
    char msg[32];
    snprintf(msg,sizeof msg,"FACE RX %u",face<0?FACE_COUNT:(unsigned)face);
    pc_log(msg);
}

static int receive(Packet *p)
{
    if (p->type==2) {
        if (!speaking) return 0;
        return decode_opus((unsigned char *)p->data,(int)p->len);
    }
    cJSON *j=cJSON_Parse(p->data);
    if (!j) return -1;
    int rc=0;
    const char *type=field(j,"type"),*state=field(j,"state");
    if (!strcmp(type,"hello")) {
        const char *id=field(j,"session_id");
        if (!*id || strlen(id)>=sizeof sid || strpbrk(id,"\"\\\r\n")) rc=-1;
        else {
            ui_emotion=FACE_NEUTRAL;
            strcpy(sid,id);
            hold_clear(1);
            decoded_since_reset=0;
            cJSON *audio=cJSON_GetObjectItemCaseSensitive(j,"audio_params");
            cJSON *rate=audio?cJSON_GetObjectItemCaseSensitive(audio,"sample_rate"):NULL;
            down_rate=cJSON_IsNumber(rate) && rate->valueint==24000?24000:16000;
#ifndef XZ_TEST
            opus_decoder_init(dec,down_rate,1);
#endif
            pc_log(down_rate==24000?"READY / 24 KHZ / F1 TALK":"READY / F1 TALK");
#ifndef XZ_TEST
            hello_at = 0;
            if (probe_channel) {
                pc_log("CHANNEL / PROBE OK");
                close_channel(1);
            } else if (talk_pending) {
                talk_pending=0;
                if (listen_now()) rc=-1;
            }
#endif
        }
    } else if (!strcmp(type,"stt") && sid[0]) {
        const char *source = field(j, "session_id");
        if (*source && strcmp(source, sid)) {
            cJSON_Delete(j);
            return 0;
        }
        if (!field(j,"text")[0]) { cJSON_Delete(j); return 0; }
        stt_at=pc_now();
        turn_stats.stt++;
        turn_report("STT");
#ifdef XZ_BT
        /* Dispatch only after receive() has released the JSON and the
         * worker has consumed this queue entry. network_stop resets tail. */
        if (!speaking && (listening || waiting_at) && turn_stats.sent &&
            speaker_request(field(j, "text")))
            rc = RX_ENTER_SPEAKER;
        else
#endif
            ui_text(field(j,"text"));
    } else if (!strcmp(type,"llm") && sid[0]) {
        const char *source=field(j,"session_id");
        if ((!*source || !strcmp(source,sid)) &&
            (speaking || waiting_at || (listening && turn_stats.stt)))
            accept_face(j,1);
    } else if (!strcmp(type,"tts") && sid[0]) {
        const char *source=field(j,"session_id");
        if (*source && strcmp(source,sid)) { cJSON_Delete(j); return 0; }
#ifndef XZ_TEST
        if (!conversation) {
            pc_log("TTS / SKIP");
            cJSON_Delete(j);
            return 0;
        }
#endif
        if (!strcmp(state,"start")) {
            endpoint_left=0;
            retry_used=ui_retry=0;
            turn_stats.tts++;
            turn_report("TTS");
            draining=0;
            drain_at=0;
#ifndef XZ_TEST
            /* The next reply may number its UDP packets from 1 again.
             * Keeping the old counter drops that audio, so 正在思考 ends
             * with nothing played. */
            xz_udp_new_stream();
#endif
            if (speaking) {
                /* The next sentence often arrives before the first one has
                 * drained. Dropping that start used to end the second round. */
                gate=(Gate){0};
                pc_log("TTS / NEXT");
            } else if (listening || duplex_active()) {
                /* Mic is already running from listen or follow-listen.
                 * Only the speaker needs to start. */
                listening=0;
                heard=0;
                used=silence=0;
                pos=total=valid=cursor=0;
                waiting_at=0;
                gate=(Gate){0};
                opus_encoder_ctl(enc,OPUS_RESET_STATE);
                opus_decoder_ctl(dec,OPUS_RESET_STATE);
                decoded_since_reset=0;
                if (render_begin()) {
                    pc_log("TTS / OPEN FAIL");
                    rc=-1;
                } else {
                    speaking=1;
                    primed=0;
#ifdef XZ_TEST
                    primed=1;
#endif
                    started=pc_now();
                    pc_log("TTS / DUAL AEC");
                }
            } else {
                /* Reopening the audio path is still the same reply. */
                unsigned pending_face=ui_emotion;
                stop_audio();
                ui_emotion=pending_face;
                gate=(Gate){0};
                opus_decoder_ctl(dec,OPUS_RESET_STATE);
                decoded_since_reset=0;
                if (duplex_begin() || render_begin()) {
                    pc_log("TTS / OPEN FAIL");
                    rc=-1;
                } else {
                    speaking=1;
                    /* The host test feeds one packet at a time and expects it to play.
                     * On device, wait until a few frames are queued so UDP jitter
                     * does not open a hole in the DMA. */
                    primed=0;
#ifdef XZ_TEST
                    primed=1;
#endif
                    started=pc_now();
                    pc_log("TTS / DUAL AEC");
                }
            }
            if (!rc && speaking) accept_face(j,0);
        } else if (!strcmp(state,"sentence_start") && speaking) {
            accept_face(j,0);
            /* Give the user time to compare the server transcript with
             * the question before replacing it with reply subtitles. */
            if (!stt_at || pc_now()-stt_at>=2300) ui_text(field(j,"text"));
        } else if (!strcmp(state,"stop") && speaking) {
            draining=1;
            primed=1;
            drain_at=pc_now();
        }
    } else if (!strcmp(type,"goodbye")) {
#ifndef XZ_TEST
        /* The server ends an idle minute with goodbye. That closes this
         * session only. It is not a Wi-Fi failure, and a goodbye for some
         * other session must not tear down the one we are in. */
        const char *bye=field(j,"session_id");
        if (!bye[0] || !sid[0] || strcmp(bye,sid)) pc_log("MQTT / BYE SKIP");
        else {
            pc_log("MQTT / BYE");
            if (xz_mqtt_up()) close_channel(0);
        }
#endif
    }
    cJSON_Delete(j);
    return rc;
}
static void offline(void)
{
    stop_audio();
    hold_clear(1);
    ui_text("");
    sid[0]=0;
#ifndef XZ_TEST
    conversation = false;
    talk_pending = channel_idle = probe_channel = 0;
    hello_at = 0;
#endif
    tail=head;
    pc_log("OFFLINE");
}
#ifndef XZ_TEST
/* Local only. Buffered dual recording and independent speaker tests. */
static void local_ready(void) { ui_mode = UI_REC; }

static int local_play(int16_t *clip, unsigned n, unsigned route, bool tone)
{
    pc_spk_stats stats={0};
    unsigned vol = ui_volume;
    if (!tone) {
        PlayGain local={0};
        play_block(&local,PLAY_CLIP,vol,clip,clip,n);
    }
    unsigned peak=0;
    for (unsigned i=0;i<n;++i) {
        int x=tone?play_tone(clip[i],vol):clip[i];
        clip[i]=(int16_t)(x*(int)vol/25);
        if (play_abs(clip[i])>peak) peak=play_abs(clip[i]);
    }
    int rc=pc_spk_play(clip,n,route,4,&ui_cancel,&stats);
    char line[96];
    snprintf(line,sizeof line,"OUT %s %u %u %u %u %u",tone?"TONE":"CLIP",
             (unsigned)ui_channel,vol,peak,stats.underrun,(unsigned)rc);
    pc_log(line);
    return rc;
}

static int acoustic_test(int meters_only)
{
    int16_t *clips = pc_frame_alloc(2 * SAMPLES * sizeof *clips);
    Meter meters[2] = {0};
    if (!clips) return -1;
    ui_cancel = false;
    ui_left = ui_right = ui_channel = 0;
    ui_mode = UI_MIC;
    int rc = pc_mic_record(clips, 2 * SAMPLES, meters, &ui_cancel, local_ready);
    if (!rc) {
        ui_left = overall(meters);
        ui_right = overall(meters + 1);
        BK_LOGI("XZ", "CH1 RMS %u CH2 RMS %u\r\n", ui_left, ui_right);
    }
    for (unsigned i = 0; !meters_only && !rc && !ui_cancel && i < 2; ++i) {
        int16_t *clip = clips + i * SAMPLES;
        ui_channel = i + 1;
        ui_mode = UI_PLAY;
        speech_shape(clip, meters + i, ui_profile);
        rc = local_play(clip, SAMPLES, PC_BOTH, false);
    }
    pc_mic_clear(clips, 2 * SAMPLES * sizeof *clips);
    pc_frame_free(clips);
    pc_mic_clear(meters, sizeof meters);
    ui_channel = 0;
    return rc == 14 ? 0 : rc;
}

static int speaker_test(void)
{
    int16_t clip[3840];
    int rc = 0;
    ui_cancel = false;
    ui_mode = UI_TONE;
    for (unsigned route = PC_LEFT; !rc && route <= PC_BOTH; ++route) {
        ui_channel = route;
        for (unsigned i = 0; i < 3840; ++i)
            clip[i] = (int16_t)edge_scale(burst_pcm(i)*3, i, 3840);
        rc = local_play(clip, 3840, route, true);
        pc_ms(90);
    }
    ui_channel = 0;
    BK_LOGI("XZ","PC2 LR BOTH RC %d\r\n",rc);
    return rc == 14 ? 0 : rc;
}
#define XZ_OTA_DEFAULT "https://api.tenclass.net/xiaozhi/ota/"
static char ota_url[180],ws_url[200],ws_token[420];
static char client_id[40],device_id[24],act_code[8];
static int ota_ready,act_wait,fw_logged;
static unsigned ota_next;
static void pin_text(const char *s)
{
    ui_pin=s && *s;
    ui_text(s?s:"");
}
static void env_put(const char *key,const char *value)
{
    if (bk_set_env_enhance(key,value,(int)strlen(value))==EF_NO_ERR) bk_save_env();
}
static void env_get(const char *key,char *dst,unsigned cap)
{
    memset(dst,0,cap);
    int n=bk_get_env_enhance(key,dst,(int)cap-1);
    if (n<0) dst[0]=0;
    else dst[n<(int)cap?(unsigned)n:cap-1]=0;
}
static void copy_str(cJSON *o,const char *name,char *dst,unsigned cap)
{
    cJSON *v=cJSON_GetObjectItemCaseSensitive(o,name);
    if (cJSON_IsString(v) && v->valuestring) snprintf(dst,cap,"%s",v->valuestring);
    else dst[0]=0;
}
static int http_post(const char *url,const char *body,char **resp)
{
    *resp=NULL;
    struct webclient_session *s=webclient_session_create(2048);
    if (!s) return -1;
    bk_webclient_set_timeout(12);
    webclient_header_fields_add(s,"Content-Type: application/json\r\n");
    webclient_header_fields_add(s,"Content-Length: %u\r\n",(unsigned)strlen(body));
    webclient_header_fields_add(s,"Device-Id: %s\r\n",device_id);
    webclient_header_fields_add(s,"Client-Id: %s\r\n",client_id);
    webclient_header_fields_add(s,"User-Agent: bk-pico/1.0.0\r\n");
    webclient_header_fields_add(s,"Accept-Language: zh-CN\r\n");
    webclient_header_fields_add(s,"Activation-Version: 1\r\n");
    int status=webclient_post(s,url,body,strlen(body));
    if (status>0) {
        size_t n=0;
        if (webclient_response(s,(void **)resp,&n)<0) { web_free(*resp); *resp=NULL; }
    }
    webclient_close(s);
    return status;
}
static char *ota_body(void)
{
    cJSON *r=cJSON_CreateObject();
    cJSON_AddNumberToObject(r,"version",2);
    cJSON_AddStringToObject(r,"language","zh-CN");
    cJSON_AddNumberToObject(r,"flash_size",8*1024*1024);
    cJSON_AddNumberToObject(r,"minimum_free_heap_size",(double)rtos_get_free_heap_size());
    cJSON_AddStringToObject(r,"mac_address",device_id);
    cJSON_AddStringToObject(r,"uuid",client_id);
    cJSON_AddStringToObject(r,"chip_model_name","bk7258");
    cJSON *chip=cJSON_AddObjectToObject(r,"chip_info");
    cJSON_AddNumberToObject(chip,"model",7258);
    cJSON_AddNumberToObject(chip,"cores",2);
    cJSON_AddNumberToObject(chip,"revision",0);
    cJSON_AddNumberToObject(chip,"features",0);
    cJSON *app=cJSON_AddObjectToObject(r,"application");
    cJSON_AddStringToObject(app,"name","xiaozhi");
    cJSON_AddStringToObject(app,"version","1.0.0");
    cJSON_AddStringToObject(app,"compile_time",__DATE__ " " __TIME__);
    cJSON_AddStringToObject(app,"idf_version","bk_avdk_smp");
    cJSON_AddStringToObject(app,"elf_sha256",
        "0000000000000000000000000000000000000000000000000000000000000000");
    cJSON *board=cJSON_AddObjectToObject(r,"board");
    cJSON_AddStringToObject(board,"type","robomon-bk-pico");
    cJSON_AddStringToObject(board,"name","robomon-bk-pico");
    cJSON_AddStringToObject(board,"mac",device_id);
    wifi_link_status_t link={0};
    netif_ip4_config_t ip={0};
    if (!bk_wifi_sta_get_link_status(&link)) {
        cJSON_AddStringToObject(board,"ssid",link.ssid);
        cJSON_AddNumberToObject(board,"rssi",link.rssi);
        cJSON_AddNumberToObject(board,"channel",link.channel);
    }
    if (!bk_netif_get_ip4_config(NETIF_IF_STA,&ip)) cJSON_AddStringToObject(board,"ip",ip.ip);
    cJSON_AddBoolToObject(cJSON_AddObjectToObject(cJSON_AddObjectToObject(r,"protocol"),"features"),"mcp",0);
    char *text=cJSON_PrintUnformatted(r);
    cJSON_Delete(r);
    return text;
}
static void activate_target(char *dst,unsigned cap)
{
    const char *base=ota_url[0]?ota_url:XZ_OTA_DEFAULT;
    snprintf(dst,cap,"%s%sactivate",base,base[strlen(base)-1]=='/'?"":"/");
}
/* 0 websocket ready, 1 activation still pending, -1 try again later. */
static int ota_check(void)
{
    char *resp=NULL;
    int status;
    if (act_wait) {
        char url[220];
        activate_target(url,sizeof url);
        status=http_post(url,"{}",&resp);
        web_free(resp);
        if (status==202) return 1;
        if (status!=200) return -1;
        act_wait=0;
        pin_text("");
    }
    char *body=ota_body();
    if (!body) return -1;
    status=http_post(ota_url[0]?ota_url:XZ_OTA_DEFAULT,body,&resp);
    cJSON_free(body);
    if (status!=200 || !resp) { web_free(resp); return -1; }
    cJSON *root=cJSON_Parse(resp);
    web_free(resp);
    if (!root) return -1;
    cJSON *fw=cJSON_GetObjectItemCaseSensitive(root,"firmware");
    cJSON *fw_url=fw?cJSON_GetObjectItemCaseSensitive(fw,"url"):NULL;
    if (!fw_logged && cJSON_IsString(fw_url) && fw_url->valuestring[0]) {
        fw_logged=1;
        pc_log("OTA / FIRMWARE URL IGNORED");
    }
    int use_mqtt=xz_mqtt_offer(cJSON_GetObjectItemCaseSensitive(root,"mqtt"));
    cJSON *sock=cJSON_GetObjectItemCaseSensitive(root,"websocket");
    if (sock) {
        copy_str(sock,"url",ws_url,sizeof ws_url);
        copy_str(sock,"token",ws_token,sizeof ws_token);
    } else ws_url[0]=0;
    cJSON *act=cJSON_GetObjectItemCaseSensitive(root,"activation");
    if (cJSON_IsObject(act)) copy_str(act,"code",act_code,sizeof act_code);
    else act_code[0]=0;
    cJSON_Delete(root);
    if (act_code[0]) {
        char line[48];
        act_wait=1;
        snprintf(line,sizeof line,"验证码 %s",act_code);
        pin_text(line);
        pc_log("ACTIVATION / SEE LCD");
        return 1;
    }
    if (use_mqtt) {
        pin_text("");
        ui_transport("MQTT");
        pc_log("OTA / MQTT+UDP");
        return 0;
    }
    ui_transport("WS");
    if (strncmp(ws_url,"ws://",5) && strncmp(ws_url,"wss://",6)) {
        pin_text("服务端没有返回 WebSocket 地址");
        pc_log("OTA / NO WEBSOCKET");
        return -1;
    }
    pin_text("");
    pc_log("OTA / WEBSOCKET");
    return 0;
}
static int connect_ws(void)
{
    if (busy || rm_wifi_state()!=RM_WIFI_UP) return -1;
    if (strncmp(ws_url,"ws://",5) && strncmp(ws_url,"wss://",6)) return -1;
    static char headers[640];
    int n=snprintf(headers,sizeof headers,
        "Protocol-Version: 1\r\nDevice-Id: %s\r\nClient-Id: %s\r\n",device_id,client_id);
    if (ws_token[0] && n>0 && n<(int)sizeof headers) {
        const char *prefix=strchr(ws_token,' ')?"":"Bearer ";
        snprintf(headers+n,sizeof headers-n,"Authorization: %s%s\r\n",prefix,ws_token);
    }
    websocket_client_input_t cfg={.uri=ws_url,.headers=headers,.buffer_size=2048,.ws_event_handler=event};
    ws=websocket_client_init(&cfg);
    if (!ws) return -1;
    busy=1;
    if (websocket_client_start(ws)) { busy=0; websocket_client_destroy(ws); return -1; }
    return 0;
}
static void load_identity(void)
{
    env_get("client_id",client_id,sizeof client_id);
    if (strlen(client_id)!=36) {
        uint8_t b[16];
        for (int i=0;i<16;i++) b[i]=(uint8_t)bk_rand();
        b[6]=(uint8_t)((b[6]&0x0f)|0x40);
        b[8]=(uint8_t)((b[8]&0x3f)|0x80);
        snprintf(client_id,sizeof client_id,
            "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
            b[0],b[1],b[2],b[3],b[4],b[5],b[6],b[7],b[8],b[9],b[10],b[11],b[12],b[13],b[14],b[15]);
        env_put("client_id",client_id);
    }
    uint8_t m[6]={0};
    if (bk_wifi_sta_get_mac(m)) memset(m,0,sizeof m);
    snprintf(device_id,sizeof device_id,"%02x:%02x:%02x:%02x:%02x:%02x",
        m[0],m[1],m[2],m[3],m[4],m[5]);
}
#include "network.h"

static Preferences old_prefs;
static unsigned save_due;
static void load_settings(void)
{
    Preferences p = {0};
    if (bk_get_env_enhance("xz_ui_v2", &p, sizeof p) != sizeof p || !valid_prefs(p)) {
        p = XZ_DEFAULTS;
        char barge[4];
        env_get("xz_barge",barge,sizeof barge);
        if (barge[0] >= '0' && barge[0] <= '2' && !barge[1]) p.barge = barge[0]-'0';
    }
    old_prefs = p;
    rm_volume(p.volume);
    ui_volume = p.volume;
    ui_profile = p.profile;
    barge_set(p.barge);
    ui_follow = p.follow;
    ui_light = p.lcd;
    ui_kbd = p.keys;
}

static void save_settings(void)
{
    Preferences p = {2,ui_volume,ui_profile,barge_get(),ui_follow,ui_light,ui_kbd};
    static Preferences pending;
    if (!valid_prefs(p)) return;
    if (memcmp(&pending,&p,sizeof p)) {
        pending = p;
        save_due = pc_now() + 1500;
    }
    if (speaking || listening || !memcmp(&old_prefs,&p,sizeof p) ||
        !expired(pc_now(),save_due)) return;
    if (bk_set_env_enhance("xz_ui_v2",&p,sizeof p) == EF_NO_ERR && bk_save_env()==EF_NO_ERR) {
        old_prefs = p;
        ui_store_error = 0;
    } else {
        save_due = pc_now() + 15000;
        ui_store_error = 1;
    }
}

static void cli_xz(char *out,int size,int argc,char **argv)
{
    Command c={0};
    if (argc<2 || argc>4 || strlen(argv[1])>=sizeof c.op ||
        (argc>2 && strlen(argv[2])>=sizeof c.param) || (argc>3 && strlen(argv[3])>=sizeof c.key)) return;
    /* Credential entry belongs to the LCD and the protected phone page. */
    if (!strcmp(argv[1],"wifi") || !strcmp(argv[1],"forget")) return;
    if (!strcmp(argv[1],"btlearn") || !strcmp(argv[1],"btclear")) return;
    strcpy(c.op,argv[1]);
    if (argc>2) strcpy(c.param,argv[2]);
    if (argc>3) strcpy(c.key,argv[3]);
    if (rtos_push_to_queue(&commands,&c,0)) pc_log("BUSY");
}
/* No recording, file, network traffic or generated sound. Exercise live
 * AEC with 30 frames of digital silence and report only timing/counters. */
static int pipeline_check(void)
{
    static const int16_t zero[N];
    int16_t discarded[N];
    unsigned level = 0, frames = 0, sent = 0;
    if (busy || connected || speaking || listening || network.state == NW_PHONE)
        return 0;
    int rc = duplex_begin();
    if (!rc) rc = render_begin();
    unsigned start = pc_now();
    while (!rc && frames < 30 && pc_now()-start < 1250) {
        int speech = capture_tick(discarded,&level);
        if (speech == -1) { pc_ms(1); continue; }
        if (speech < 0) { rc = 21; break; }
        ++frames;
        int result = render_play(zero);
        if (result < 0) rc = 22;
        if (result == 0) ++sent;
    }
    unsigned ms = pc_now()-start;
    if (!rc && (frames != 30 || sent < 22 || ms < 520 || ms > 760)) rc = 23;
    duplex_end();
    pc_mic_clear(discarded,sizeof discarded);
    BK_LOGI("XZ","PC2 PIPE FRAMES %u PUSH %u MS %u RC %d\r\n",frames,sent,ms,rc);
    return rc;
}

#ifdef XZ_BT
#include "wake_mode.h"
#include "standby.h"
#include "bt_mode.h"
#endif
/* Synthetic zero input only. No ADC, speaker, recording or transmit. */
static void codec_check(void)
{
    if (speaking || listening || waiting_at || duplex_active() || conversation) {
        pc_log("BUSY");
        return;
    }
    static const int16_t zero[3*N];
    unsigned char packet[512];
    unsigned total_ms = 0, peak_ms = 0, count = 0;
    if (bk_pm_module_vote_cpu_freq(PM_DEV_ID_AUDIO, PM_CPU_FRQ_320M) != BK_OK)
        return;
    opus_encoder_ctl(enc, OPUS_RESET_STATE);
    for (; count < 6; ++count) {
        unsigned t = pc_now();
        if (opus_encode(enc, zero, 3*N, packet, sizeof packet) <= 0) break;
        unsigned ms = pc_now() - t;
        total_ms += ms;
        if (ms > peak_ms) peak_ms = ms;
        pc_ms(1);
    }
    opus_encoder_ctl(enc, OPUS_RESET_STATE);
    bk_pm_module_vote_cpu_freq(PM_DEV_ID_AUDIO, PM_CPU_FRQ_DEFAULT);
    BK_LOGI("XZ","CODEC N %u SUM %u MAX %u\r\n",count,total_ms,peak_ms);
}

static int command(Command *c)
{
#ifdef XZ_BT
    if (!strcmp(c->op,"call")) { call_report(); return 0; }
    if (call_owner && strcmp(c->op,"status") && strcmp(c->op,"lcd") &&
        strcmp(c->op,"bt") && strcmp(c->op,"turn") && strcmp(c->op,"vol") &&
        strcmp(c->op,"up") && strcmp(c->op,"down")) {
        call_stop();
        call_defer(1000);
    }
    if ((panel_force || hello_at || probe_channel) &&
        (!strcmp(c->op,"bton") || !strcmp(c->op,"btkey"))) return 0;
    if (!strcmp(c->op,"bt")) {
        char link_line[64];
        snprintf(link_line,sizeof link_line,"BTLINK PWM %u %d",bt_depth(),bt_adjustment());
        pc_log(link_line);
        voice_health();
    }
    if (bt_command(c->op)) return 0;
#endif
    if (net_command(c)) return 0;
    if (!strcmp(c->op,"pipe")) return pipeline_check();
    if (!strcmp(c->op,"speed")) { codec_check(); return 0; }
    if (!strcmp(c->op,"panel")) {
        if (panel_force || conversation || talk_pending || hello_at || probe_channel) return 0;
        if (bk_pm_module_vote_cpu_freq(PM_DEV_ID_AUDIO, PM_CPU_FRQ_320M) != BK_OK)
            return -1;
        panel_initial_frames=frame_count;
        panel_initial_errors=ui_errors;
        panel_test_at=pc_now();
        panel_force=1;
        return 0;
    }
    if (!strcmp(c->op,"linktest")) {
        if (channel_idle && !talk_pending && !panel_force) probe_channel=1;
        return 0;
    }
    if (!strcmp(c->op,"status")) {
        BK_LOGI("XZ","WIFI MODE %u / STATION %u\r\n",network.wifi_mode,rm_wifi_state());
        BK_LOGI("XZ","PC2 NET %u COUNT %u LINK %u VOL %d PROFILE %u GATE %d FOLLOW %u\r\n",
                network.state, network.count, rm_wifi_state(), ui_volume, ui_profile,
                barge_get(), ui_follow);
        return 0;
    }
    if (!strcmp(c->op,"turn")) {
        turn_report("STAT");
        voice_health();
        return 0;
    }
    if (!strcmp(c->op,"lcd")) { ui_report(); return 0; }
    if (!strcmp(c->op,"up") || !strcmp(c->op,"down") || !strcmp(c->op,"vol")) {
        int n=ui_volume;
        if(!strcmp(c->op,"vol")){
            char *end;
            long value=strtol(c->param,&end,10);
            if(!*c->param || *end || value<0 || value>25){pc_log("VOL 0-25");return 0;}
            n=(int)value;
        }else n+=c->op[0]=='u'?1:-1;
        if(n<0)n=0;
        if(n>25)n=25;
        rm_volume(n);ui_volume=n;
        return 0;
    }
    if (!strcmp(c->op,"barge")) {
        if (c->param[0]<'0' || c->param[0]>'3' || c->param[1]) return 0;
        barge_set(c->param[0]-'0');
        return 0;
    }
    if (!strcmp(c->op,"finish") && listening) return end_turn(1);
    if (!strcmp(c->op,"stop")) {
        if (hello_at && xz_mqtt_up()) xz_mqtt_stop();
        close_channel(1);
        return 0;
    }
    if (!strcmp(c->op,"talk") && !speaking && !listening) {
        if (panel_force || probe_channel || hello_at) return 0;
        if (!sid[0]) {
            if (channel_idle && xz_mqtt_up()) talk_pending=1;
            return 0;
        }
        return listen_now();
    }
    if (speaking || listening || waiting_at) { pc_log("BUSY"); return 0; }
    if (!strcmp(c->op,"check") || !strcmp(c->op,"mic"))
        return acoustic_test(!strcmp(c->op,"mic"));
    if (!strcmp(c->op,"tone")) return speaker_test();
    unsigned val=strtoul(c->param,NULL,10);
    if (!strcmp(c->op,"delay") && val<1000) echo_delay(val);
    else if (!strcmp(c->op,"gate") && val && val<32768) threshold=val;
    else pc_log("xz talk/stop/config/mic/tone/check/delay/gate/vol/barge/lcd");
    return 0;
}
static void worker(void *arg)
{
    static const struct cli_command cmd={"xz","BK Pico voice",cli_xz};
    static const char hello_ws[]="{\"type\":\"hello\",\"version\":1,\"transport\":\"websocket\","
        "\"features\":{\"aec\":false},"
        "\"audio_params\":{\"format\":\"opus\",\"sample_rate\":16000,\"channels\":1,\"frame_duration\":60}}";
    static const char hello_udp[]="{\"type\":\"hello\",\"version\":3,\"transport\":\"udp\","
        "\"features\":{\"aec\":false},"
        "\"audio_params\":{\"format\":\"opus\",\"sample_rate\":16000,\"channels\":1,\"frame_duration\":60}}";
    pc_ms(350);
    history=psram_malloc(PRE*sizeof *history);
    queue=psram_malloc(Q*sizeof(Packet));
    enc=psram_malloc(opus_encoder_get_size(1));
    dec=psram_malloc(opus_decoder_get_size(1));
    if (!history || !queue || !enc || !dec || output(RM_AMP,false) || duplex_init() ||
        opus_encoder_init(enc,16000,1,OPUS_APPLICATION_VOIP) || opus_decoder_init(dec,16000,1) ||
        rtos_init_queue(&commands,"xz",sizeof(Command),5) || cli_register_command(&cmd)) {
        pc_log("INIT FAILED"); return;
    }
    /* The SDK default favours compression over the 60 ms packet deadline. */
    if (opus_encoder_ctl(enc, OPUS_SET_COMPLEXITY(0)) != OPUS_OK ||
        opus_encoder_ctl(enc, OPUS_SET_BITRATE(16000)) != OPUS_OK ||
        opus_encoder_ctl(enc, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE)) != OPUS_OK) {
        pc_log("OPUS / INIT FAIL");
        return;
    }
    rm_radio_init();
#ifdef XZ_BT
    rm_speaker_init();
    wake_load();
    call_load();
    pc_log("PC2.1 / F5 BLUETOOTH / USB UPDATE");
#endif
    load_settings();
    ui_start();
    pc_log("BK Pico / xz ready / PC2");
    pc_log("XZ / TURN 21");
    voice_health();
    pc_log("PICO PWM / DUAL MIC / F9 WIFI / F4 SET");
    load_identity();
    network_init();
    int online=0;
    unsigned reopen_at=0;
    for (;;) {
        pc_ms(1);
        rm_radio_poll();
#ifdef XZ_BT
        bt_poll();
#endif
        unsigned link=rm_wifi_state();
        uint32_t now=pc_now();
#ifdef XZ_BT
        if (ui_bt) {
            online=0;
            reopen_at=0;
            overflow=0;
            tail=head;
            Command ctl;
            if (!rtos_pop_from_queue(&commands,&ctl,0)) {
                command(&ctl);
                scrub(&ctl,sizeof ctl);
            }
            network_sync();
            ui_state();
            pc_ms(5);
            continue;
        }
#endif
        network_poll(link,now);
        save_settings();
        if (link==RM_WIFI_UP && network.state==NW_UP && !ota_ready && !busy && !sid[0] &&
            (!ota_next || expired(now,ota_next))) {
            int st=ota_check();
            ota_next=pc_now()+(st==1?5000:8000);
            if (!st) ota_ready=1;
        }
        if (link==RM_WIFI_UP && network.state==NW_UP && ota_ready && !xz_portal_running() && !busy && !sid[0]) {
            if (!reopen_at) reopen_at=now+2000;
            else if (expired(now,reopen_at)) {
                reopen_at=now+8000;
                if (xz_mqtt_wanted()) xz_mqtt_start();
                else connect_ws();
            }
        } else if (link!=RM_WIFI_UP || busy || sid[0] || !ota_ready) reopen_at=0;
        if (!connected && online) {
            online=0;
            offline();
        }
        if (connected && !online) {
            online=1;
            if (xz_mqtt_up()) {
                channel_idle=1;
                pc_log("CHANNEL / READY");
            } else if (send_frame(hello_ws,(int)strlen(hello_ws),0)) goto fail;
        }
        if (channel_idle && (talk_pending || probe_channel) && xz_mqtt_up()) {
            channel_idle=0;
            hello_at=pc_now();
            pc_log("CHANNEL / OPENING");
            if (send_frame(hello_udp,(int)strlen(hello_udp),0)) {
                xz_mqtt_stop();
                goto fail;
            }
        }
        if (hello_at && pc_now()-hello_at >= 8000) {
            pc_log("CHANNEL / TIMEOUT");
            xz_mqtt_stop();
            goto fail;
        }
        if (panel_force && pc_now()-panel_test_at >= 4000) {
            panel_force=0;
            bk_pm_module_vote_cpu_freq(PM_DEV_ID_AUDIO, PM_CPU_FRQ_DEFAULT);
            BK_LOGI("XZ","PANEL TEST FRAMES %u ERR %u\r\n",
                    frame_count-panel_initial_frames,ui_errors-panel_initial_errors);
        }
        Command c;
        if (!rtos_pop_from_queue(&commands,&c,0)) {
            int rc=command(&c);
            scrub(&c,sizeof c);
            if (rc) goto fail;
#ifdef XZ_BT
            if (ui_bt) { online=0; continue; }
#endif
        }
        if (conversation && (panel_age() > 1600 || panel_bad >= 3 || (ui_errors > 0 && !frame_count))) {
            /* A stuck LCD task also means Esc cannot be read. Stop upload
             * before tearing down the session. Never restart the mic here. */
            pc_log("PANEL / STALL");
            talk_pending = 0;
            conversation = false;
            stop_audio();
            if (xz_mqtt_up()) xz_mqtt_stop();
            else if (sid[0]) control("\"type\":\"abort\"");
            continue;
        }
        if (atomic_exchange(&overflow,0)) goto fail;
        /* Mic and speaker run before the TLS read. A full MQTT wait used to
         * let the capture ring fill and then get reported as a mic fault.
         * Fill the speaker before AEC, then once more after it. */
        for (int i=0;i<4;i++) if (feed_speaker()) goto fail;
        if (speaking && pc_now()-health_at>=1800) voice_health();
        if (waiting_at && !speaking && !listening) {
            unsigned level;
            int16_t junk[N];
            int ready = capture_tick(junk, &level);
            if (ready < -1 || endpoint_tick(ready >= 0)) goto fail;
        }
        if ((speaking || listening) && (pc_now()-started>90000 || tick())) goto fail;
        if (feed_speaker()) goto fail;
        if (link!=RM_WIFI_UP && xz_mqtt_up()) xz_mqtt_stop();
        else if (xz_mqtt_up()) xz_mqtt_poll();
        while (connected && tail!=head) {
            Packet *p=queue+tail%Q;
            if (p->type==2) {
                /* Listening drops late TTS. Before tts-start, keep it: the
                 * JSON that opens the mouth is often still behind these frames. */
                if (!(listening && !speaking)) hold_push(p);
                tail++;
                continue;
            }
            {
                int rc=receive(p);
                tail++;
#ifdef XZ_BT
                if (rc == RX_ENTER_SPEAKER) {
                    pc_log("PC2 / VOICE TO BT");
                    bt_command("btkey");
                    online=0;
                    break;
                }
#endif
                if (rc) goto fail;
            }
            break;
        }
#ifdef XZ_BT
        if (ui_bt) continue;
#endif
        /* Consume queued replies before acting on the response deadline. */
        if (waiting_at && tail==head && connected && link==RM_WIFI_UP && conversation) {
            int action=wait_expired();
            if (action<0) goto fail;
            if (action==2) {
                pc_log("WAIT / TIMEOUT");
                close_channel(1);
                ui_text("回复超时，按 F1 再试");
            }
        }
        if (speaking && !primed && (hold_count()>=3 || pc_now()-started>=200)) {
            primed=1;
            gate=(Gate){0};
            pc_log("TTS / BUFFERED");
        }
        if (speaking && primed && pos==total && (conceal || hold_count())) {
            if (hold_take()) goto fail;
        }
        if (draining && speaking && pos==total && !conceal && !hold_count() &&
            render_drained()) {
            if (ui_follow) { if (begin_auto_listen()) goto fail; }
            else close_channel(1);
        } else if (draining && drain_at && pc_now()-drain_at > 10000) {
            pc_log("DRAIN / TIMEOUT");
            close_channel(1);
        }
        ui_state();
#ifdef XZ_BT
        /* Match only on a healthy, idle home page. Training works offline
         * too. No connection or conversation is started by enrollment. */
        bool idle=!conversation && !speaking && !listening && !waiting_at &&
                  !probe_channel && !hello_at && !talk_pending && !panel_force &&
                  !ui_pin && ui_bios && frame_count && panel_age()<1600 && !panel_bad &&
                  !scan_request && network.state!=NW_SCAN && network.state!=NW_PHONE &&
                  network.state!=NW_JOIN && network.state!=NW_RETRY;
        bool ready=idle && ui_mode==UI_READY && connected && link==RM_WIFI_UP &&
                   network.state==NW_UP && (sid[0] || (channel_idle && xz_mqtt_up()));
        if (call_poll(ready,idle && (ready || ui_mode==UI_OFF || ui_mode==UI_ERROR)) &&
            connected && wake_nav==HOME && ui_mode==UI_READY && !panel_bad &&
            panel_age()<1600 && rm_wifi_state()==RM_WIFI_UP) {
            /* Same channel handshake as F1, with no keyword PCM or text. */
            Command talk={.op="talk"};
            if (command(&talk)) goto fail;
            ui_state();
        }
#endif
        pc_ms(2);
        continue;
fail:
        close_channel(1);
        hold_clear(0);
        error_at=pc_now();
        ui_state();
        tail=head;
        pc_log("XZ / ERROR");
    }
}
int main(void)
{
    static beken_thread_t thread;
    bk_init();
    if (rtos_create_thread(&thread,BEKEN_DEFAULT_WORKER_PRIORITY,"xz",worker,65536,NULL)) pc_log("TASK FAILED");
    return 0;
}
#endif
