#ifndef XZ_TEST
#include "port.inc"
#include "bk_private/bk_cli.h"
#include <modules/wifi.h>
#include <modules/opus.h>
#include <bk_websocket_client.h>
#endif
#include <cJSON.h>
#include <stdatomic.h>
#include "duplex.h"
#include "gate.h"

enum { MTU=1536, Q=96, PRE=9 };
typedef struct { unsigned len,type; char data[MTU+1]; } Packet;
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
static unsigned cursor,valid,used,pos,total,threshold=180,started,silence;
static int speaking,listening,heard;
static Gate gate;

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
        memcpy(p->data,e->data_ptr,p->len);
        p->data[p->len]=0;
        head=h+1;
    }
}
static int send_frame(const char *p,int n,int binary)
{
    sending=1;
    int sent=-1;
    if (connected) sent=binary?websocket_client_send_binary(ws,p,n,300):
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
    speaking=listening=heard=0;
    pos=total=valid=used=cursor=0;
}
static int listen_now(void)
{
    if (!sid[0] || listening) return -1;
    int cut=speaking;
    if (cut) {
        mute_now();
        speaking=0;
        pos=total=0;
        if (control("\"type\":\"abort\"")) return -1;
    } else if (duplex_begin()) return -1;
    if (control("\"type\":\"listen\",\"state\":\"start\",\"mode\":\"manual\"")) return -1;
    listening=1;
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
    return n>0?send_frame((char *)packet,n,1):-1;
}
static int end_turn(void)
{
    static const int16_t zeros[N];
    while (used) if (encode(zeros)) return -1;
    stop_audio();
    waiting_at=pc_now();
    pc_log("WAIT TTS");
    return control("\"type\":\"listen\",\"state\":\"stop\"");
}
static int tick(void)
{
    unsigned level;
    int16_t *frame=history[cursor];
    int speech=capture_tick(frame,&level);
    if (speech<0) return 0;
    ui_level=level;
    cursor=(cursor+1)%PRE;
    if (valid<PRE) valid++;
    if (speaking) {
        if (interrupt_voice(&gate,speech,level,threshold)) {
            if (listen_now()) return -1;
            for (unsigned i=valid;i;i--) if (encode(history[(cursor+PRE-i)%PRE])) return -1;
        } else if (pos<total) {
            if (render_tick(pcm+pos)) return -1;
            unsigned peak=0;
            for(int i=0;i<N;i++){
                int a=pcm[pos+i];if(a<0)a=-a;
                if((unsigned)a>peak)peak=a;
            }
            ui_level=peak/4;
            pos+=N;
        } else mute_now();
    } else if (listening) {
        if (encode(frame)) return -1;
        if (speech && level>=threshold) { heard=1; silence=0; }
        else silence++;
        if ((heard && silence>=35) || pc_now()-started>15000) return end_turn();
    }
    return 0;
}
static const char *field(cJSON *o,const char *name)
{
    cJSON *v=cJSON_GetObjectItemCaseSensitive(o,name);
    return cJSON_IsString(v)?v->valuestring:"";
}
static int receive(Packet *p)
{
    if (p->type==2) {
        if (!speaking) return 0;
        int n=opus_decode(dec,(unsigned char *)p->data,p->len,pcm,6*N,0);
        if (n<=0 || n%N) return -1;
        pos=0;
        total=n;
        return 0;
    }
    cJSON *j=cJSON_Parse(p->data);
    if (!j) return -1;
    int rc=0;
    const char *type=field(j,"type"),*state=field(j,"state");
    if (!strcmp(type,"hello")) {
        const char *id=field(j,"session_id");
        if (!*id || strlen(id)>=sizeof sid || strpbrk(id,"\"\\\r\n")) rc=-1;
        else { strcpy(sid,id); pc_log("READY / ap_cmd xz talk"); }
    } else if (!strcmp(type,"stt") && sid[0]) {
        ui_text(field(j,"text"));
    } else if (!strcmp(type,"tts") && sid[0]) {
        if (!strcmp(state,"start") && !speaking && !listening) {
            stop_audio();
            gate=(Gate){0};
            opus_decoder_ctl(dec,OPUS_RESET_STATE);
            if (duplex_begin()) rc=-1;
            else { speaking=1; started=pc_now(); pc_log("TTS / DUAL AEC"); }
        } else if (!strcmp(state,"sentence_start") && speaking) {
            ui_text(field(j,"text"));
        } else if (!strcmp(state,"stop") && speaking) {
            pc_ms(22);
            stop_audio();
        }
    }
    cJSON_Delete(j);
    return rc;
}
static void offline(void)
{
    stop_audio();
    ui_text("");
    sid[0]=0;
    tail=head;
    pc_log("OFFLINE");
}
#ifndef XZ_TEST
/* Record locally, then play the clip while monitoring the two ADC channels.
 * No connection or uploads. Keep the same VAD and gate as online playback. */
static int acoustic_test(void)
{
    enum { COUNT=150 };
    int16_t *clip=psram_malloc(COUNT*N*sizeof(int16_t));
    if (!clip) return -1;
    Gate g={0};
    int rc=-1;
    unsigned peak=0,voices=0;
    ui_cancel=0;
    ui_mode=UI_REC;
    if (duplex_begin()) goto done;
    pc_log("LOCAL / SAY A SENTENCE / 3 SEC");
    for (int i=0;i<2*COUNT;i++) {
        unsigned t=pc_now(),level;
        int v;
        int16_t *dst=i<COUNT ? clip+i*N : history[0];
        while ((v=capture_tick(dst,&level))<0) {
            if (pc_now()-t>300) goto done;
            pc_ms(1);
        }
        ui_level=level;
        if(ui_cancel){rc=0;goto done;}
        if (i<COUNT) continue;
        if (i==COUNT){ui_mode=UI_PLAY;pc_log("LOCAL / PLAYBACK");}
        if (level>peak) peak=level;
        voices+=v;
        if (interrupt_voice(&g,v,level,threshold)) {
            mute_now();
            BK_LOGI("XZ","LOCAL / CUT %d ms\r\n",(i-COUNT)*20);
            break;
        }
        if (render_tick(clip+(i-COUNT)*N)) goto done;
    }
    pc_ms(22);
    BK_LOGI("XZ","LOCAL / MAX AVG %u VAD FRAMES %u\r\n",peak,voices);
    rc=0;
done:
    ui_level=0;
    duplex_end();
    memset(clip,0,COUNT*N*sizeof(int16_t));
    psram_free(clip);
    return rc;
}
static int connect_ws(char *uri)
{
    if (busy || rm_wifi_state()!=RM_WIFI_UP || strncmp(uri,"ws://",5)) return -1;
    uint8_t m[6];
    if (bk_wifi_sta_get_mac(m)) return -1;
    static char headers[180];
    snprintf(headers,sizeof headers,"Protocol-Version: 1\r\nDevice-Id: %02x:%02x:%02x:%02x:%02x:%02x\r\n"
        "Client-Id: 00000000-0000-4000-8000-%02x%02x%02x%02x%02x%02x\r\n",
        m[0],m[1],m[2],m[3],m[4],m[5],m[0],m[1],m[2],m[3],m[4],m[5]);
    websocket_client_input_t cfg={.uri=uri,.headers=headers,.buffer_size=2048,.ws_event_handler=event};
    ws=websocket_client_init(&cfg);
    if (!ws) return -1;
    busy=1;
    if (websocket_client_start(ws)) { busy=0; websocket_client_destroy(ws); return -1; }
    return 0;
}
static void cli_xz(char *out,int size,int argc,char **argv)
{
    Command c={0};
    if (argc<2 || argc>4 || strlen(argv[1])>=sizeof c.op ||
        (argc>2 && strlen(argv[2])>=sizeof c.param) || (argc>3 && strlen(argv[3])>=sizeof c.key)) return;
    strcpy(c.op,argv[1]);
    if (argc>2) strcpy(c.param,argv[2]);
    if (argc>3) strcpy(c.key,argv[3]);
    if (rtos_push_to_queue(&commands,&c,0)) pc_log("BUSY");
}
static int command(Command *c)
{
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
    if (!strcmp(c->op,"stop")) {
        if (listening) return end_turn();
        stop_audio();
        return sid[0]?control("\"type\":\"abort\""):0;
    }
    if (!strcmp(c->op,"talk") && !speaking && !listening && sid[0]) return listen_now();
    if (speaking || listening) { pc_log("BUSY"); return 0; }
    if (!strcmp(c->op,"check") && !busy) return acoustic_test();
    if (!strcmp(c->op,"wifi") && !busy) return rm_join(c->param,c->key);
    if (!strcmp(c->op,"ws")) return connect_ws(c->param);
    if (!strcmp(c->op,"tone")) {ui_mode=UI_TONE;return rm_tone();}
    if (!strcmp(c->op,"mic")) {
        ui_mode=UI_MIC;
        unsigned p[2]={0};
        int rc=rm_mic(p);
        BK_LOGI("XZ","MIC1 %u MIC2 %u\r\n",p[0],p[1]);
        return rc;
    }
    unsigned val=strtoul(c->param,NULL,10);
    if (!strcmp(c->op,"delay") && val<1000) echo_delay(val);
    else if (!strcmp(c->op,"gate") && val && val<32768) threshold=val;
    else pc_log("xz wifi/ws/talk/stop/mic/tone/check/delay/gate/vol/lcd");
    return 0;
}
static void worker(void *arg)
{
    static const struct cli_command cmd={"xz","BK Pico voice",cli_xz};
    static const char hello[]="{\"type\":\"hello\",\"version\":1,\"transport\":\"websocket\","
        "\"audio_params\":{\"format\":\"opus\",\"sample_rate\":16000,\"channels\":1,\"frame_duration\":60}}";
    pc_ms(350);
    queue=psram_malloc(Q*sizeof(Packet));
    enc=psram_malloc(opus_encoder_get_size(1));
    dec=psram_malloc(opus_decoder_get_size(1));
    if (!queue || !enc || !dec || output(RM_AMP,false) || duplex_init() ||
        opus_encoder_init(enc,16000,1,OPUS_APPLICATION_VOIP) || opus_decoder_init(dec,16000,1) ||
        rtos_init_queue(&commands,"xz",sizeof(Command),3) || cli_register_command(&cmd)) {
        pc_log("INIT FAILED"); return;
    }
    rm_radio_init();
    ui_start();
    pc_log("BK Pico / xz ready");
    int online=0;
    for (;;) {
        pc_ms(1);
        rm_radio_poll();
        if (!connected && online) {
            online=0;
            offline();
        }
        if (connected && !online) {
            online=1;
            if (send_frame(hello,sizeof hello-1,0)) goto fail;
        }
        Command c;
        if (!rtos_pop_from_queue(&commands,&c,0)) {
            int rc=command(&c);
            memset(&c,0,sizeof c);
            if (rc) goto fail;
        }
        if (atomic_exchange(&overflow,0)) goto fail;
        if (connected && pos==total && tail!=head) {
            int rc=receive(queue+tail%Q);
            tail++;
            if (rc) goto fail;
        }
        if ((speaking || listening) && (pc_now()-started>90000 || tick())) goto fail;
        ui_state();
        continue;
fail:
        stop_audio();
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
    if (rtos_create_thread(&thread,BEKEN_DEFAULT_WORKER_PRIORITY,"xz",worker,32768,NULL)) pc_log("TASK FAILED");
    return 0;
}
#endif
