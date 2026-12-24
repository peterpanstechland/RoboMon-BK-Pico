#include "board.h"
#include <common/bk_include.h>
#include <modules/wifi.h>
#include <components/netif.h>
#include <components/event.h>
#include <string.h>
#include <stdio.h>
#include <stdatomic.h>

enum { MAX_AP=24 };
static wifi_scan_ap_info_t found[MAX_AP];
static int n;
static _Atomic bool scanning,finished;
static unsigned state;
static uint32_t started,checked,scan_time;
static bool events_ok;

static int scan_done(void *arg,event_module_t module,int id,void *data)
{
    (void)arg; (void)module; (void)id; (void)data;
    if (scanning) finished=true;
    return BK_OK;
}
void rm_radio_init(void)
{
    events_ok=bk_event_register_cb(EVENT_MOD_WIFI,EVENT_WIFI_SCAN_DONE,scan_done,NULL)==BK_OK;
    if (!events_ok) pc_log("WIFI / EVENT FAILED");
}
int rm_ap_count(void) { return scanning?-1:n; }
const char *rm_ap_name(unsigned i) { return i<(unsigned)n ? found[i].ssid : ""; }
int rm_ap_rssi(unsigned i) { return i<(unsigned)n ? found[i].rssi : 0; }
int rm_ap_auth(unsigned i) { return i<(unsigned)n ? (int)found[i].security : 0; }
int rm_ap_channel(unsigned i) { return i<(unsigned)n ? found[i].channel : 0; }
unsigned rm_wifi_state(void) { return state; }
int rm_scan(void)
{
    if (!events_ok || scanning || state==RM_WIFI_JOIN) return PC_INVALID;
    n=0; finished=false; scanning=true; scan_time=pc_now();
    if (bk_wifi_scan_start(NULL)!=BK_OK) { scanning=false; return PC_IO; }
    pc_log("WIFI / SCANNING");
    return 0;
}
int rm_leave(void)
{
    if (state!=RM_WIFI_OFF && bk_wifi_sta_stop()!=BK_OK) return PC_IO;
    state=RM_WIFI_OFF;
    pc_log("WIFI / STA OFF");
    return PC_OK;
}
int rm_join(const char *ssid,const char *key)
{
    if (!ssid || !key || scanning || !*ssid || strlen(ssid)>32 ||
        (*key && strlen(key)<8) || strlen(key)>63) return PC_INVALID;
    if (state!=RM_WIFI_OFF && rm_leave()) return PC_IO;
    wifi_sta_config_t cfg={0};
    memcpy(cfg.ssid,ssid,strlen(ssid));
    memcpy(cfg.password,key,strlen(key));
    int e=bk_wifi_sta_set_config(&cfg);
    volatile unsigned char *p=(volatile unsigned char *)&cfg;
    for (unsigned i=0;i<sizeof(cfg);i++) p[i]=0;
    if (e || bk_wifi_sta_start()!=BK_OK) {
        state=RM_WIFI_FAIL;
        return PC_IO;
    }
    started=pc_now();
    state=RM_WIFI_JOIN;
    pc_log("WIFI / JOINING");
    return PC_OK;
}
static void results(void)
{
    wifi_scan_result_t list={0};
    if (bk_wifi_scan_get_result(&list)==BK_OK) {
        for (int i=0;list.aps && i<list.ap_num;i++) {
            wifi_scan_ap_info_t ap=list.aps[i];
            ap.ssid[sizeof(ap.ssid)-1]=0;
            if (!ap.ssid[0]) continue;
            int j=0;
            for (;j<n && strcmp(ap.ssid,found[j].ssid);j++);
            if (j<n && found[j].rssi>=ap.rssi) continue;
            if (j==MAX_AP) {
                if (ap.rssi<=found[j-1].rssi) continue;
                j--;
            }
            if (j==n) n++;
            while (j && ap.rssi>found[j-1].rssi) {found[j]=found[j-1];j--;}
            found[j]=ap;
        }
        char buf[64];
        snprintf(buf,sizeof buf,"WIFI / %d AP / %d STORED",list.ap_num,n);
        pc_log(buf);
        bk_wifi_scan_free_result(&list);
    } else pc_log("WIFI / RESULT ERROR");
    scanning=false;
}
void rm_radio_poll(void)
{
    uint32_t t=pc_now();
    if (scanning && atomic_exchange(&finished,false)) results();
    if (scanning && t-scan_time>15000) {
        bk_wifi_scan_stop();
        scanning=false;
        pc_log("WIFI / SCAN TIMEOUT");
    }
    if ((state!=RM_WIFI_UP && state!=RM_WIFI_JOIN) || t-checked<1000) return;
    checked=t;
    wifi_link_status_t link={0};
    netif_ip4_config_t ip={0};
    bool up=bk_wifi_sta_get_link_status(&link)==BK_OK &&
        (link.state==WIFI_LINKSTATE_STA_GOT_IP || link.state==WIFI_LINKSTATE_STA_CONNECTED) &&
        bk_netif_get_ip4_config(NETIF_IF_STA,&ip)==BK_OK && *ip.ip && strcmp(ip.ip,"0.0.0.0");
    if (up && state!=RM_WIFI_UP) {
        state=RM_WIFI_UP;
        char buf[64];
        snprintf(buf,sizeof buf,"WIFI / IP %.15s / %d DBM",ip.ip,link.rssi);
        pc_log(buf);
    } else if (!up && state==RM_WIFI_UP) {
        state=RM_WIFI_JOIN;
        started=t;
        pc_log("WIFI / LINK LOST");
    } else if (!up && t-started>30000) {
        bk_wifi_sta_stop(); state=RM_WIFI_FAIL;
        pc_log("WIFI / JOIN TIMEOUT");
    }
}
