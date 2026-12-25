/* Run the same policy as the device with a fake station, clock and flash.
 * No SDK, radios, credentials or public service needed. */
#define XZ_NET_TEST
#include <assert.h>
#include <stdatomic.h>
#include <stdio.h>
#include "prefs.h"

typedef struct { char op[12],param[160],key[64]; } Command;
enum { RM_WIFI_OFF, RM_WIFI_JOIN, RM_WIFI_UP, RM_WIFI_FAIL };
enum { EF_NO_ERR=0, WIFI_SECURITY_NONE=0, NETIF_IF_STA=0 };
typedef struct { char ip[16]; } netif_ip4_config_t;
static unsigned ticks, joins, writes;
static bool has_record, write_error, phone, enabled;
static unsigned connected, tail,head,busy,ws,listening,speaking,waiting_at;
static unsigned talk_pending, channel_idle, probe_channel, hello_at;
static unsigned conversation,ota_ready,act_wait,ota_next;
static char sid[96],ws_url[200],ws_token[420],ota_url[180];
static atomic_flag network_guard=ATOMIC_FLAG_INIT;
static NetworkView published_net;
static bool network_dirty;
static WifiProfile flash;
static int bk_set_env_enhance(const char *key,const void *data,int size)
{
    assert(!strcmp(key,"xz_net_v2") && size==sizeof flash);
    if (write_error) return -1;
    memcpy(&flash,data,size);
    writes++;
    has_record=true;
    return 0;
}
static int bk_get_env_enhance(const char *key,void *data,int size)
{
    assert(!strcmp(key,"xz_net_v2") && size==sizeof flash);
    if (!has_record) return 0;
    memcpy(data,&flash,size);
    return size;
}
static void env_get(const char *name,char *data,unsigned n)
{
    if (!strcmp(name,"xz_rejoin")) snprintf(data,n,"%u",enabled);
    else snprintf(data,n,"%s",!strcmp(name,"wifi_ssid")?"Legacy":"");
}
static void env_put(const char *key,const char *value)
{
    assert(!strcmp(key,"xz_rejoin"));
    enabled=*value=='1';
}
static int rm_join(const char *s,const char *key)
{
    assert(!phone && valid_wifi(s,key,""));
    ++joins;
    return 0;
}
static int xz_portal_start(char *s,unsigned n,const char *key)
{
    assert(!phone && !key[0]);
    snprintf(s,n,"Test");
    phone=true;
    return 0;
}
static int bk_netif_get_ip4_config(int id,netif_ip4_config_t *ip)
{
    assert(!id);
    strcpy(ip->ip,"192.0.2.1");
    return 0;
}
#define pc_now() ticks
#define pc_log(s) ((void)0)
#define xz_portal_running() phone
#define xz_portal_take(p) 0
#define xz_portal_stop() (phone=false)
#define bk_fill_rand(data,n) (memset(data,1,n),0)
#define bk_save_env() 0
#define ef_del_env(k) ((void)0)
#define rm_ap_count() 1
#define rm_ap_name(i) "Studio"
#define rm_ap_rssi(i) (-45)
#define rm_ap_auth(i) 1
#define rm_scan() ((void)0)
#define rm_leave() ((void)0)
#define stop_audio() ((void)0)
#define hold_clear(n) ((void)0)
#define xz_mqtt_wanted() 0
#define xz_mqtt_up() 0
#define xz_mqtt_stop() ((void)0)
#define xz_mqtt_forget() ((void)0)
#define websocket_client_destroy(s) ((void)0)
#define pin_text(s) ((void)0)
#include "network.h"
int main(void)
{
    network_init();
    talk_pending = channel_idle = probe_channel = hello_at = 1;
    service_reset();
    assert(!talk_pending && !channel_idle && !probe_channel && !hello_at);
    network_poll(RM_WIFI_OFF,ticks);
    assert(network.saved && !joins && !phone && !writes);
    assert(net_command(&(Command){.op="scan"}));
    network_poll(RM_WIFI_OFF,ticks);
    assert(published_net.state==NW_LIST && published_net.count==1);
    const Command trial={.op="wifi",.param="Studio",.key="test-only"};
    assert(net_command(&trial));
    assert(joins==1 && !writes && network.state==NW_JOIN);
    ticks+=20001;
    network_poll(RM_WIFI_JOIN,ticks);
    assert(network.state==NW_FAIL && !writes && !candidate.key[0]);
    net_command(&trial);
    network_poll(RM_WIFI_UP,ticks);
    assert(network.state==NW_UP && writes==1 && enabled && !strcmp(flash.ssid,"Studio"));
    network_poll(RM_WIFI_JOIN,ticks);
    assert(network.state==NW_RETRY);
    for (unsigned i=0;i<3;i++) {
        ticks+=7000;
        network_poll(RM_WIFI_OFF,ticks);
        assert(network.state==NW_JOIN);
        network_poll(RM_WIFI_FAIL,ticks);
    }
    assert(network.state==NW_FAIL && writes==1 && joins==5);
    net_command(&(Command){.op="config"});
    network_poll(RM_WIFI_OFF,ticks);
    assert(network.state==NW_PHONE && phone);
    ticks+=180001;
    network_poll(RM_WIFI_OFF,ticks);
    assert(!phone && network.state==NW_EXPIRED && !network.secret[0]);
    net_command(&(Command){.op="rejoin"});
    network_poll(RM_WIFI_OFF,ticks);
    assert(network.state==NW_JOIN);
    net_command(&(Command){.op="leave"});
    assert(network.state==NW_SAVED && !candidate.key[0]);
    net_command(&(Command){.op="forget"});
    assert(!network.saved && !flash.key[0] && !flash.ssid[0] && !enabled);
    write_error=true;
    net_command(&trial);
    network_poll(RM_WIFI_UP,ticks);
    assert(network.state==NW_STORE_ERR && !enabled && !candidate.key[0]);
    puts("PASS network: first boot, scan, timeout, save on IP, retry cap, AP expiry, cancel, forget, storage failure");
}
