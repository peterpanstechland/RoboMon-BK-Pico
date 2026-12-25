/* Desktop-only snapshots of the exact LCD drawing code. */
#include <assert.h>
#include "panel_draw.h"
static uint16_t fb[320*320];
static void snapshot(const char *suffix)
{
    PanelView v={UI_OFF,0,68,0,12,0,200,0,NULL};
    draw_panel(fb,&v);
    char file[64];
    snprintf(file,sizeof file,"ui-%s.rgb565",suffix);
    FILE *f=fopen(file,"wb");
    assert(f && fwrite(fb,2,320*320,f)==320*320);
    fclose(f);
}
int main(void)
{
    NetworkView mock={.state=NW_LIST,.saved=true,.count=7,.ssid="RoboMon Studio"};
    panel_net=&mock;
    panel_prefs=XZ_DEFAULTS;
    panel_link="WS";
    for (unsigned i=0;i<mock.count;i++) {
        snprintf(mock.list[i].name,33,"Studio network %u",i+1);
        mock.list[i].rssi=-32-6*i;
        mock.list[i].auth=i!=4;
    }
    snapshot("home");
#ifdef XZ_BT
    panel_bt=1;
    panel_seconds=120;
    snapshot("pair");
    panel_bt=2;
    snapshot("paired");
    panel_bt=3;
    panel_hz=44100;
    panel_frames=12000;
    panel_peak=18000;
    snapshot("playing");
    wake_page=WK_LISTEN;
    snapshot("wake-listen");
    panel_bt=2;
    wake_page=WK_SAY2;
    snapshot("wake-learn");
    wake_page=WK_PREP2;
    wake_note=WH_SPEED;
    snapshot("wake-repeat");
    wake_note=WH_NONE;
    wake_page=WK_OFF;
    panel_bt=5;
    snapshot("leaving");
    panel_bt=0;
#endif
    menu.page=SETUP;
    snapshot("settings");
#ifdef XZ_BT
    menu.row=XZ_WAKE;
    snapshot("call-setting");
    switch_page(&menu,WAKE_SETUP);
    snapshot("call-idle");
    call_ui.training=1;
    wake_page=WK_SAY1;
    snapshot("call-learn");
    call_ui.training=0;
    call_ui.enabled=call_ui.saved=1;
    call_ui.notice=CN_SAVED;
    snapshot("call-saved");
    switch_page(&menu,WAKE_DELETE);
    snapshot("call-delete");
    switch_page(&menu,HOME);
    PanelView ready={UI_READY,2,82,0,11,0,200,0,NULL};
    panel_monitor=1;
    draw_panel(fb,&ready);
    FILE *armed=fopen("ui-call-armed.rgb565","wb");
    assert(armed && fwrite(fb,2,320*320,armed)==320*320);
    fclose(armed);
    panel_monitor=0;
#endif
    menu.page=WIFI_MENU;
    snapshot("wifi");
    menu.page=ACCESS_POINTS;
    snapshot("list");
    menu.page=NAME_EDIT;
    snapshot("ssid");
    menu.page=KEY_EDIT;
    strcpy(menu.name,"Studio network 1");
    menu.typed=10;
    menu.secure=true;
    snapshot("key");
    menu.page=CONFIRM_FORGET;
    snapshot("forget");
    menu.page=PROGRESS;
    mock.state=NW_PHONE;
    strcpy(mock.secret,"TESTONLY2345");
    strcpy(mock.ap,"Xiaozhi-DEMO");
    mock.seconds=180;
    snapshot("phone");
    mock.state=NW_UP;
    strcpy(mock.ip,"192.168.10.137");
    snapshot("joined");
    menu.page=HOME;
    for(int m=0;m<UI_COUNT;m++){
        PanelView v={m,m<=UI_JOIN?0:2,42,0,25,645,950,0,NULL};
        if(m==UI_SPEAK)v.caption="你好，我是小智。今天想聊些什么？";
        const char *p=panel_titles[m];
        while(*p)assert(symbol(next_rune(&p),28));
        draw_panel(fb,&v);
        char file[32];
        snprintf(file,sizeof file,"screen-%02d.rgb565",m);
        FILE *f=fopen(file,"wb");
        assert(f && fwrite(fb,2,320*320,f)==320*320);fclose(f);
    }
    char fragment[]={0xe6,0};
    const char *p=fragment;
    assert(next_rune(&p)=='?' && !*p);
    printf("PASS %d display states\n",UI_COUNT);
}
