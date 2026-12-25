#include "board.h"
#include <common/bk_include.h>
#include <os/os.h>
#include "bk_private/bk_cli.h"
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

static beken_queue_t requests;
static const bk_fg_bus bus={rm_fg_read,rm_fg_write};
static bool pins;
static _Atomic unsigned light,pack,flags,wifi;
static uint32_t sampled;
static const char *const charger[]={"LATCH","FAULT","CHG","IDLE"};
static const char *const network[]={"OFF","JOIN","UP","FAIL"};
static const char *const audio[]={"OFF","PAIR","LINK","PLAY","ERR"};
static const char *const bluetooth[]={"OFF","INIT","ADV","LINK","ERR"};
typedef struct { char op,ssid[33],key[64]; } request;
static void erase(request *msg)
{
    volatile unsigned char *p=(volatile unsigned char *)msg;
    for (unsigned i=0;i<sizeof *msg;i++) p[i]=0;
}
void rm_led(bool on)
{
    if (!pins) return;
    pc_out(RM_LED,on);
    light=on;
}
static void sample(void)
{
    bk_fg_sample s={0};
    int rc=bk_fg_wake(&bus);
    if (!rc) rc=bk_fg_read(&bus,&s);
    pack=rc?0:((unsigned)s.millivolts<<16)|s.soc_centi_percent;
    flags=bk_charge(rm_pin_read(BK_STAT1),rm_pin_read(BK_STAT2)) |
        ((!rm_pin_read(BK_FG_ALRT_N) || s.low_latched)?4u:0u) |
        (rc==BK_FG_IO?8u:rc==BK_FG_WAIT?16u:rc?32u:0u);
    sampled=pc_now();
}
void rm_power(char *buf,size_t n)
{
    unsigned v=pack,f=flags;
    if (!pins) snprintf(buf,n,"BK / GPIO ERROR");
    else if (!v) snprintf(buf,n,"BK %s / %s%s",f&8?"NO ACK":f&16?"WAIT":"--",
             charger[f&3],f&4?" !":"");
    else snprintf(buf,n,"BK %uMV %u%% %s%s",v>>16,((v&65535)+50)/100,charger[f&3],f&4?" !":"");
}
void rm_summary(char *buf,size_t n)
{
    snprintf(buf,n,"W:%s B:%s A:%s",network[rm_wifi_state()],bluetooth[rm_ble_state()],audio[rm_speaker_state()]);
}
void rm_status_packet(uint8_t p[12])
{
    unsigned v=pack;
    p[0]=1; p[1]=light; p[2]=wifi; p[3]=rm_speaker_state();
    p[4]=flags; p[5]=v!=0;
    p[6]=v>>16; p[7]=v>>24; p[8]=v; p[9]=v>>8;
    p[10]=9; p[11]=5;
}
void rm_test(char op,char *buf,size_t n)
{
    int e=0;
    switch (op) {
    case 'h': pc_health(buf,n); return;
    case 'l': rm_led(!light); snprintf(buf,n,"LED / %s",light?"ON":"OFF"); return;
    case '+': case '-': {
        unsigned v=rm_get_volume();
        if (op=='+' && v<25) rm_volume(v+1);
        if (op=='-' && v) rm_volume(v-1);
        snprintf(buf,n,"J9 VOL %u / 25",rm_get_volume());
        return;
    }
    case 'e': case 'k': case 'z': case 'r': case '1': case '2': case 'u': case 'i':
    case 'm': case 't':
        if (!pins || (rm_speaker_state() && rm_speaker_state()!=4)) {
            snprintf(buf,n,"AUDIO BUSY / CHECK"); return;
        }
        if (op!='m' && op!='t') {
            e=rm_diagnostic(op,buf,n);
            if (!e) return;
        } else if (op=='m') {
            unsigned peak[2];
            e=rm_mic(peak);
            if (!e) {snprintf(buf,n,"MIC %u / %u PP",peak[0],peak[1]); return;}
        } else {
            e=rm_tone();
            if (!e) {snprintf(buf,n,"I2S / 1 KHZ SENT"); return;}
        }
        break;
    case 'b': e=rm_ble_toggle(); break;
    case 'a': e=pins?rm_speaker_toggle():PC_IO; break;
    case 's': e=rm_scan(); break;
    case 'd': e=rm_leave(); break;
    default: e=PC_INVALID;
    }
    if (e) snprintf(buf,n,"REQUEST ERROR / %d",e);
    else if (op=='s') snprintf(buf,n,"WIFI / SCANNING");
    else rm_summary(buf,n);
}
static void cli(char *out,int size,int argc,char **argv)
{
    (void)out; (void)size;
    request m={0};
    static const struct { const char *name; char op; } commands[]={
        {"status",'?'},{"health",'h'},{"led",'l'},{"mic",'m'},{"tone",'t'},{"ble",'b'},{"audio",'a'},
        {"scan",'s'},{"leave",'d'},{"join",'j'},{"vol",'v'},{"gain",'g'},{"pga",'p'},
        {"sync",'y'},{"levels",'e'},{"probe",'k'},{"zero",'z'},{"record",'r'},
        {"mic1",'1'},{"mic2",'2'},{"raw1",'u'},{"raw2",'i'},{"stop",'x'}
    };
    if (argc>=2) for (unsigned i=0;i<sizeof commands/sizeof commands[0];i++)
        if (!strcmp(argv[1],commands[i].name)) { m.op=commands[i].op; break; }
    if (!m.op || (m.op=='j' ? (argc<3 || argc>4 || !*argv[2] || strlen(argv[2])>32 ||
                               (argc==4 && strlen(argv[3])>63)) :
        strchr("vgpy",m.op) ? (argc!=3 || !*argv[2] || strlen(argv[2])>2 ||
                                strspn(argv[2],"0123456789")!=strlen(argv[2])) : argc!=2)) {
        pc_log("robo status|health|mic|levels|tone|zero|probe|record|mic1|mic2|raw1|raw2|stop");
        pc_log("robo vol 0-25|gain 0-63|pga 0-15|sync 0-1|led|ble|audio|scan|leave|join SSID [KEY]");
        return;
    }
    if (m.op=='x') { rm_cancel(); return; }
    if (argc>=3) strcpy(m.ssid,argv[2]);
    if (argc==4) strcpy(m.key,argv[3]);
    if (rtos_push_to_queue(&requests,&m,0)!=BK_OK) pc_log("BOARD / BUSY");
    erase(&m);
}
void rm_init(void)
{
    static const struct cli_command command={"robo","RoboMon board and radio tests",cli};
    rm_volume(6);
    pins=rm_pin_setup()==PC_OK;
    if (pins) {
        rm_led(true); pc_ms(90); rm_led(false);
        sample();
    }
    char s[48]; rm_power(s,sizeof s); pc_log(s);
    rm_radio_init(); rm_ble_init(); rm_speaker_init();
    if (rtos_init_queue(&requests,"rm_cli",sizeof(request),3) || cli_register_command(&command))
        pc_log("BOARD / CLI FAILED");
    else pc_log("ROBOMON / EVT R1 / BOARD 2.5 / AUDIO R2 / ap_cmd robo status");
}
void rm_poll(void)
{
    if (pins && pc_now()-sampled>=5000) sample();
    rm_radio_poll(); rm_ble_poll(); rm_speaker_poll();
    wifi=rm_wifi_state();
    request m;
    if (!requests || rtos_pop_from_queue(&requests,&m,0)!=BK_OK) return;
    char buf[64];
    if (m.op=='?') {
        pc_log("BOARD 2.5 / EVT R1");
        pc_log("AUDIO R2 / HEALTH + DUAL ADC");
        rm_settings(buf,sizeof buf); pc_log(buf);
        rm_power(buf,sizeof buf); pc_log(buf);
        rm_summary(buf,sizeof buf); pc_log(buf);
        snprintf(buf,sizeof buf,"LED %u / FLAGS %02X / APS %d",(unsigned)light,(unsigned)flags,rm_ap_count());
        rm_speaker_stats();
    } else if (m.op=='j') {
        snprintf(buf,sizeof buf,"WIFI / JOIN RC %d",rm_join(m.ssid,m.key));
    } else if (strchr("vgpy",m.op)) {
        unsigned v=0;
        for (char *p=m.ssid;*p;p++) v=v*10+*p-'0';
        if (rm_config(m.op,v)) snprintf(buf,sizeof buf,"RANGE ERROR");
        else rm_settings(buf,sizeof buf);
    } else rm_test(m.op,buf,sizeof buf);
    erase(&m);
    pc_log(buf);
}
