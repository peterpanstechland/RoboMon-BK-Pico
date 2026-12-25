/* The host callback only queues SBC media. Audio clocks and decoding run
 * in a dedicated task, independent of key polling and SPI rendering. */
#include "board.h"
#include <common/bk_include.h>
#include <os/os.h>
#include <components/bluetooth/bk_dm_bluetooth_types.h>
#include <components/bluetooth/bk_dm_bt_types.h>
#include <components/bluetooth/bk_dm_bt.h>
#include <components/bluetooth/bk_dm_gap_bt.h>
#include <components/bluetooth/bk_dm_a2dp.h>
#include <driver/sbc.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include "sbc_packet.h"

static RmPool pool;
static _Atomic unsigned qfull,invalid,output_fail,max_slots;
static _Atomic unsigned profile_end,acl_end;
static beken_queue_t queue;
static _Atomic bool allowed,connected,streaming,running;
static _Atomic unsigned packets,frames,loss,rate,init,generation;
static bk_bd_addr_t peer;
static bk_bt_linkkey_storage_t bond;
static bool bonded;
static uint32_t opened;
static sbcdecodercontext_t decoder;
/* Retry only on the J9 DMA path. XiaoZhi already waits for its PWM queue
 * and consumes the resampler input on each call. Never replay a partial write
 * or pass data from a previous Bluetooth session to the new one. */
static bool send_frame(unsigned session)
{
    uint32_t start = pc_now();
    while (allowed && streaming && generation == session) {
        unsigned sent = rm_stream_push((const int16_t *)decoder.pcm_sample,
                                       decoder.pcm_length, decoder.channel_number);
        if (sent || pc_now() - start >= 6) return sent == decoder.pcm_length;
#ifdef XZ_BT
        return false;
#else
        pc_ms(1);
#endif
    }
    return false;
}

static void media(const uint8_t *buf,uint16_t len)
{
    unsigned session=generation;
    if (!allowed || !streaming || !buf || !queue) return;
    if (len>RM_MTU || len<5) {invalid++; loss++; return;}
    RmMedia *packet=rm_claim(&pool,buf,len,session);
    if (!packet) {qfull++; loss++; return;}
    unsigned used=(unsigned)__builtin_popcount(pool.busy);
    if (used>max_slots) max_slots=used;
    if (!allowed || !streaming || session!=generation) {
        rm_release(&pool,packet);
        return;
    }
    if (rtos_push_to_queue(&queue,&packet,0)!=BK_OK) {
        rm_release(&pool,packet);
        qfull++;
        loss++;
    } else packets++;
}
static void decode(void *arg)
{
    (void)arg;
    RmMedia *msg=NULL;
    unsigned active=0,active_session=0;
    for (;;) {
        /* One release point covers all continue/break/stop paths. Never
         * reset the pool while an earlier session has a packet in flight. */
        if (msg) rm_release(&pool,msg);
        msg=NULL;
        bool got=rtos_pop_from_queue(&queue,&msg,40)==BK_OK;
        if (!got) msg=NULL;
        unsigned current=rate;
        if (active && (!streaming || !allowed || current!=active || active_session!=generation)) {
            rm_stream_stop(); bk_sbc_decoder_deinit();
            running=false; active=0;
        }
        if (!msg || !streaming || !allowed || !current || msg->generation!=generation) continue;
        if (!active) {
            running=true;
            if (!allowed || !streaming || msg->generation!=generation) {
                running=false;
                continue;
            }
            if (bk_sbc_decoder_init(&decoder)!=BK_OK || rm_stream_start(current)) {
                pc_log("A2DP / AUDIO INIT ERROR");
                bk_sbc_decoder_deinit();
                running=streaming=false;
                continue;
            }
            active=current;
            active_session=msg->generation;
#ifdef XZ_BT
            pc_log("A2DP / PCM TO PICOCALC");
#else
            pc_log("A2DP / PCM TO I2S");
#endif
        }
        unsigned count=msg->data[0]&15;
        if (!count || (msg->data[0]&0xf0)) {invalid++;loss++;continue;}
        unsigned off=1;
        for (unsigned i=0;i<count && streaming && allowed && msg->generation==generation;i++) {
            unsigned len=rm_sbc_length(msg->data+off,msg->len-off,active);
            if (!len) {invalid++;loss++;break;}
            int result=bk_sbc_decoder_frame_decode(&decoder,msg->data+off,len);
            off+=len;
            if (result<0 || !decoder.pcm_length || decoder.pcm_length>128) {
                invalid++; loss++; continue;
            }
            if (!send_frame(msg->generation)) {
                if (msg->generation!=generation || !streaming || !allowed) break;
                output_fail++;
                loss++;
                continue;
            }
            frames++;
        }
    }
}
static void a2dp(bk_a2dp_cb_event_t event,bk_a2dp_cb_param_t *p)
{
    if (!p) return;
    switch(event) {
    case BK_A2DP_PROF_STATE_EVT:
        init=(p->a2dp_prof_stat.action || p->a2dp_prof_stat.status)?4:2;
        break;
    case BK_A2DP_CONNECTION_STATE_EVT:
        if (p->conn_state.state==BK_A2DP_CONNECTION_STATE_CONNECTED) {
            if (!allowed) {
                bk_bt_a2dp_sink_disconnect(p->conn_state.remote_bda);
                break;
            }
            memcpy(peer,p->conn_state.remote_bda,sizeof peer);
            connected=true;
            bk_bt_gap_set_visibility(BK_BT_NON_CONNECTABLE,BK_BT_NON_DISCOVERABLE);
            pc_log("A2DP / CONNECTED");
        } else if (p->conn_state.state==BK_A2DP_CONNECTION_STATE_DISCONNECTED) {
            profile_end=1u+(unsigned)p->conn_state.disc_rsn;
            streaming=connected=allowed=false; rate=0; generation++;
            bk_bt_gap_set_visibility(BK_BT_NON_CONNECTABLE,BK_BT_NON_DISCOVERABLE);
            pc_log("A2DP / CLOSED");
        }
        break;
    case BK_A2DP_AUDIO_CFG_EVT:
        rate=p->audio_cfg.mcc.type==0?p->audio_cfg.mcc.cie.sbc_codec.sample_rate:0;
        break;
    case BK_A2DP_AUDIO_STATE_EVT:
        if (p->audio_state.state==BK_A2DP_AUDIO_STATE_STARTED) {
            if (allowed && !streaming) {
                generation++;
                streaming=true;
            }
        } else {
            streaming=false;
            generation++;
        }
        break;
    default: break;
    }
}
static void classic(bk_gap_bt_cb_event_t event,bk_bt_gap_cb_param_t *p)
{
    if (!p) return;
    if (event==BK_BT_GAP_ACL_DISCONN_CMPL_STAT_EVT) {
        if (!memcmp(peer,p->acl_disconn_cmpl_stat.bda,sizeof peer))
            acl_end=1u+(unsigned)p->acl_disconn_cmpl_stat.reason;
    } else if (event==BK_BT_GAP_LINK_KEY_REQ_EVT) {
        bk_bt_linkkey_storage_t key={0};
        memcpy(key.addr,p->link_key_req.bda,6);
        bool match=allowed && bonded && !memcmp(key.addr,bond.addr,6);
        bk_bt_gap_linkkey_reply(match,match?&bond:&key);
    } else if (event==BK_BT_GAP_LINK_KEY_NOTIF_EVT && allowed) {
        memcpy(bond.addr,p->link_key_notif.bda,6);
        memcpy(bond.link_key,p->link_key_notif.link_key,sizeof bond.link_key);
        bonded=true;
    } else if (event==BK_BT_GAP_CFM_REQ_EVT) {
        bk_bt_gap_ssp_confirm_reply(p->cfm_req.bda,allowed && !connected);
    }
}
void rm_speaker_init(void)
{
    static beken_thread_t thread;
    static uint8_t name[]="RoboMon Audio";
    init=1;
    if (rtos_init_queue(&queue,"rm_media",sizeof(RmMedia *),RM_QUEUE)!=BK_OK ||
        rtos_create_thread(&thread,BEKEN_DEFAULT_WORKER_PRIORITY,"rm_decode",decode,6144,NULL)!=BK_OK ||
        bk_bt_gap_register_callback(classic) || bk_bt_gap_set_device_class(COD_SOUNDBAR) ||
        bk_bt_gap_set_local_name(name,sizeof name-1) ||
        bk_bt_gap_set_visibility(BK_BT_NON_CONNECTABLE,BK_BT_NON_DISCOVERABLE) ||
        bk_bt_a2dp_register_callback(a2dp) || bk_bt_a2dp_sink_init(0)) {
        init=4;
        pc_log("A2DP / INIT ERROR");
    }
}
void rm_speaker_poll(void)
{
    if (init==2) {
        init=bk_bt_a2dp_sink_register_data_callback(media)?4:3;
        pc_log(init==3?"A2DP / READY":"A2DP / CALLBACK ERROR");
    }
    if (allowed && !connected && pc_now()-opened>=120000) rm_speaker_toggle();
}
unsigned rm_speaker_state(void)
{
    if (init==4) return 4;
    return running?3:connected?2:allowed?1:0;
}
int rm_speaker_toggle(void)
{
    if (init!=3) return PC_IO;
    if (allowed || connected) {
        allowed=streaming=false;
        generation++;
        int e=bk_bt_gap_set_visibility(BK_BT_NON_CONNECTABLE,BK_BT_NON_DISCOVERABLE);
        if (connected && bk_bt_a2dp_sink_disconnect(peer)) e=PC_IO;
        return e;
    }
    if (running) return PC_INVALID;
    packets=frames=loss=0;
    qfull=invalid=output_fail=max_slots=profile_end=acl_end=0;
    opened=pc_now(); allowed=true;
    if (bk_bt_gap_set_visibility(BK_BT_CONNECTABLE,BK_BT_DISCOVERABLE)) {
        allowed=false;
        return PC_IO;
    }
    pc_log("A2DP / PAIR RoboMon Audio / 120S");
    return 0;
}
void rm_speaker_stats(void)
{
    char text[112];
    snprintf(text,sizeof text,"A2DP / INIT %u MODE %u / %u HZ / PACKETS %u FRAMES %u DROPS %u PEAK %u",
        (unsigned)init,rm_speaker_state(),(unsigned)rate,(unsigned)packets,(unsigned)frames,(unsigned)loss,rm_peak());
    pc_log(text);
    /* Usage includes the decoder. End reasons are stored plus one so
     * zero always means no such callback since the pairing window. */
    snprintf(text,sizeof text,"BTLINK FLOW %u %u %u %u %u %u %u",
             (unsigned)__builtin_popcount(pool.busy),(unsigned)max_slots,
             (unsigned)qfull,(unsigned)invalid,(unsigned)output_fail,
             (unsigned)profile_end,(unsigned)acl_end);
    pc_log(text);
}

/* Poll from the application task. The decoder releases the hardware before
 * clearing running, so state zero is the handoff point for voice output. */
unsigned rm_speaker_rate(void) { return rate; }
unsigned rm_speaker_frames(void) { return frames; }
unsigned rm_speaker_drops(void) { return loss; }
unsigned rm_speaker_seconds(void)
{
    unsigned elapsed=pc_now()-opened;
    return allowed && !connected && elapsed<120000 ? (120000-elapsed+999)/1000 : 0;
}
