#ifndef XZ_TEST
#include "port.inc"
#include "bk_private/bk_cli.h"
#include <modules/wifi.h>
#include <modules/opus.h>
#include <bk_websocket_client.h>
#include "bk_ef.h"
#include "portal.h"
#include "pc_mic.h"
#include "pc_speaker.h"
#include "pc_voice_gain.h"
#include <components/netif.h>
#include <components/webclient.h>
#include <driver/trng.h>
extern void bk_webclient_set_timeout(int timeout_sec);
#endif
#include <cJSON.h>
#include <stdatomic.h>
#include "duplex.h"
#include "gate.h"

enum { MTU=1536, Q=96, PRE=9, HOLD_N=8, HOLD_CAP=1280 };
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
static int16_t history[PRE][N],pcm[6*N],up[3*N];
static struct { unsigned len; uint32_t seq; uint8_t data[HOLD_CAP]; } holdq[HOLD_N];
static unsigned cursor,valid,used,pos,total,threshold=180,started,silence;
static unsigned hold_h,hold_t,play_seq,drain_at;
static int speaking,listening,heard,draining,primed,conceal,decoded_since_reset,hold_dropped,down_rate=16000;
static void hold_clear(int reset_seq);
static Gate gate;
#ifndef XZ_TEST
static bool conversation;
static int talk_pending;
#endif

#ifdef XZ_TEST
static unsigned waiting_at,ui_level;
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
    waiting_at=ui_level=0;
    duplex_end();
#ifndef XZ_TEST
    ui_left = ui_right = 0;
    pc_mic_clear(history, sizeof history);
    pc_mic_clear(up, sizeof up);
#endif
    speaking=listening=heard=draining=primed=0;
    drain_at=0;
    pos=total=valid=used=cursor=0;
}
static int listen_now(void)
{
    if (!sid[0] || listening) return -1;
    int cut=speaking;
    if (cut) {
        mute_now();
        speaking=draining=primed=0;
        drain_at=0;
        pos=total=0;
        hold_clear(0);
        if (control("\"type\":\"abort\",\"reason\":\"wake_word_detected\"")) return -1;
    } else if (duplex_begin()) {
        pc_log("LISTEN / MIC FAIL");
        return -1;
    }
    if (control("\"type\":\"listen\",\"state\":\"start\",\"mode\":\"auto\"")) {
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
    started=pc_now();
    silence=used=0;
    opus_encoder_ctl(enc,OPUS_RESET_STATE);
    pc_log(cut?"BARGE-IN":"LISTEN");
    return 0;
}
static int encode(const int16_t *frame)
{
    memcpy(up+used*N,frame,2*N);
    if (++used<3) return 0;
    used=0;
    unsigned char packet[512];
    int n=opus_encode(enc,up,3*N,packet,sizeof packet);
    if (n<=0) return -1;
    if (!send_frame((char *)packet,n,1)) return 0;
#ifndef XZ_TEST
    pc_log("LISTEN / UDP FAIL");
#endif
    return -1;
}
static int end_turn(void)
{
    static const int16_t zeros[N];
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
    pc_log("WAIT TTS");
    return control("\"type\":\"listen\",\"state\":\"stop\"");
}
static int tick(void)
{
    unsigned level;
    int16_t *frame=history[cursor];
    int speech=capture_tick(frame,&level);
    if (speech < -1) return -1;
    if (speech < 0) return 0;
#ifndef XZ_TEST
    ui_left = mic_level(0);
    ui_right = mic_level(1);
#endif
    ui_level=level;
    cursor=(cursor+1)%PRE;
    if (valid<PRE) valid++;
    if (speaking) {
        /* Prefill ticks keep the mic ring moving, but they must not age the
         * barge gate: that grace belongs to the start of real audio.
         * Playback is fed from the main loop, not from this mic tick. */
        if (primed && interrupt_voice(&gate,capture_local(),level,threshold)) {
            if (listen_now()) return -1;
            for (unsigned i=valid;i;i--) if (encode(history[(cursor+PRE-i)%PRE])) return -1;
        }
    } else if (listening) {
        if (encode(frame)) return -1;
        if (speech && level>=threshold) { heard=1; silence=0; }
        else silence++;
#ifndef XZ_TEST
        if (ui_follow) {
            /* Continuous mode. The server decides the end of the turn.
             * A local listen stop after a short pause is what dropped
             * round two: the stop went out, no reply came back. */
            if (heard && silence==35) pc_log("LISTEN / SERVER");
            if (pc_now()-started>60000) return end_turn();
            return 0;
        }
#endif
        if ((heard && silence>=35) || pc_now()-started>15000) return end_turn();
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
        ui_level=peak/4;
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
    if (data) decoded_since_reset=1;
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
    if (!sid[0] || control("\"type\":\"listen\",\"state\":\"start\",\"mode\":\"auto\"")) return -1;
    listening=1;
#ifndef XZ_TEST
    conversation = true;
#endif
    waiting_at=0;
    ui_text("");
    heard=0;
    started=pc_now();
    silence=used=0;
    pc_log("LISTEN");
    return 0;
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
            /* F1 during reconnect is remembered until this hello lands. */
            if (talk_pending) {
                talk_pending=0;
                if (listen_now()) rc=-1;
            }
#endif
        }
    } else if (!strcmp(type,"stt") && sid[0]) {
        ui_text(field(j,"text"));
    } else if (!strcmp(type,"tts") && sid[0]) {
#ifndef XZ_TEST
        if (!conversation) {
            pc_log("TTS / SKIP");
            cJSON_Delete(j);
            return 0;
        }
#endif
        if (!strcmp(state,"start")) {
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
                stop_audio();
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
        } else if (!strcmp(state,"sentence_start") && speaking) {
            ui_text(field(j,"text"));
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
            if (xz_mqtt_up()) xz_mqtt_stop();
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
#endif
    tail=head;
    pc_log("OFFLINE");
}
#ifndef XZ_TEST
/* Offline only. Same fixed-length dual recording and G2 playback as SPK 1.3. */
static void local_ready(void) { ui_mode = UI_REC; }

static int local_play(int16_t *clip, unsigned n, unsigned route)
{
    pc_spk_stats stats;
    unsigned vol = ui_volume;
    for (unsigned i = 0; i < n; ++i)
        clip[i] = (int16_t)((int)clip[i] * (int)vol / 25);
    return pc_spk_play(clip, n, route, 4, &ui_cancel, &stats);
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
        rc = local_play(clip, SAMPLES, PC_BOTH);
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
    for (unsigned route = PC_LEFT; !rc && route <= PC_RIGHT; ++route) {
        ui_channel = route;
        for (unsigned i = 0; i < 3840; ++i)
            clip[i] = (int16_t)edge_scale(burst_pcm(i)*3, i, 3840);
        rc = local_play(clip, 3840, route);
        pc_ms(90);
    }
    ui_channel = 0;
    BK_LOGI("XZ","PC2 LR RC %d\r\n",rc);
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
#include "bt_mode.h"
#endif
static int command(Command *c)
{
#ifdef XZ_BT
    if (bt_command(c->op)) return 0;
#endif
    if (net_command(c)) return 0;
    if (!strcmp(c->op,"pipe")) return pipeline_check();
    if (!strcmp(c->op,"status")) {
        BK_LOGI("XZ","WIFI MODE %u / STATION %u\r\n",network.wifi_mode,rm_wifi_state());
        BK_LOGI("XZ","PC2 NET %u COUNT %u LINK %u VOL %d PROFILE %u GATE %d FOLLOW %u\r\n",
                network.state, network.count, rm_wifi_state(), ui_volume, ui_profile,
                barge_get(), ui_follow);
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
    if (!strcmp(c->op,"finish") && listening) return end_turn();
    if (!strcmp(c->op,"stop")) {
        talk_pending = 0;
        conversation = false;
        hold_clear(0);
        stop_audio();
        return sid[0]?control("\"type\":\"abort\""):0;
    }
    if (!strcmp(c->op,"talk") && !speaking && !listening) {
        if (!sid[0]) { talk_pending = 1; return 0; }
        talk_pending = 0;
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
        "\"features\":{\"aec\":true},"
        "\"audio_params\":{\"format\":\"opus\",\"sample_rate\":16000,\"channels\":1,\"frame_duration\":60}}";
    static const char hello_udp[]="{\"type\":\"hello\",\"version\":3,\"transport\":\"udp\","
        "\"features\":{\"aec\":true},"
        "\"audio_params\":{\"format\":\"opus\",\"sample_rate\":16000,\"channels\":1,\"frame_duration\":60}}";
    pc_ms(350);
    queue=psram_malloc(Q*sizeof(Packet));
    enc=psram_malloc(opus_encoder_get_size(1));
    dec=psram_malloc(opus_decoder_get_size(1));
    if (!queue || !enc || !dec || output(RM_AMP,false) || duplex_init() ||
        opus_encoder_init(enc,16000,1,OPUS_APPLICATION_VOIP) || opus_decoder_init(dec,16000,1) ||
        rtos_init_queue(&commands,"xz",sizeof(Command),5) || cli_register_command(&cmd)) {
        pc_log("INIT FAILED"); return;
    }
    rm_radio_init();
#ifdef XZ_BT
    rm_speaker_init();
    pc_log("PC2.1 / F5 BLUETOOTH / USB UPDATE");
#endif
    load_settings();
    ui_start();
    pc_log("BK Pico / xz ready / PC2");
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
            const char *hello=xz_mqtt_wanted()?hello_udp:hello_ws;
            if (send_frame(hello,(int)strlen(hello),0)) {
                if (xz_mqtt_up()) xz_mqtt_stop();
                goto fail;
            }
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
        if (atomic_exchange(&overflow,0)) goto fail;
        /* Mic and speaker run before the TLS read. A full MQTT wait used to
         * let the capture ring fill and then get reported as a mic fault.
         * Fill the speaker before AEC, then once more after it. */
        for (int i=0;i<4;i++) if (feed_speaker()) goto fail;
        if (waiting_at && !speaking && !listening) {
            unsigned level;
            int16_t junk[N];
            if (pc_now()-waiting_at>30000) {
                pc_log("WAIT / TIMEOUT");
                conversation=false;
                stop_audio();
            } else capture_tick(junk,&level);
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
                if (rc) goto fail;
            }
            break;
        }
        if (speaking && !primed && (hold_count()>=3 || pc_now()-started>=200)) {
            primed=1;
            gate=(Gate){0};
            pc_log("TTS / BUFFERED");
        }
        if (speaking && primed && pos==total && (conceal || hold_count())) {
            if (hold_take()) goto fail;
        }
        if (draining && drain_at && pc_now()-drain_at>1500) {
            if (ui_follow) { if (begin_auto_listen()) goto fail; }
            else { conversation=false; stop_audio(); }
        } else if (draining && speaking && pos==total && !conceal && !hold_count() &&
                   render_drained()) {
            if (ui_follow) { if (begin_auto_listen()) goto fail; }
            else { conversation=false; stop_audio(); }
        }
        ui_state();
        pc_ms(2);
        continue;
fail:
        conversation=false;
        stop_audio();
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
    if (rtos_create_thread(&thread,BEKEN_DEFAULT_WORKER_PRIORITY,"xz",worker,40960,NULL)) pc_log("TASK FAILED");
    return 0;
}
#endif
