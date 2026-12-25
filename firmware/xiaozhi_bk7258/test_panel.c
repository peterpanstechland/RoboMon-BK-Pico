/* Desktop-only snapshots of the exact LCD drawing code. */
#include <assert.h>
#include "panel_draw.h"
static uint16_t fb[320*320];
static void snapshot(const char *suffix)
{
    PanelView v={UI_OFF,0,68,0,12,0,200,0,NULL,FACE_NEUTRAL};
    draw_panel(fb,&v);
    char file[64];
    snprintf(file,sizeof file,"ui-%s.rgb565",suffix);
    FILE *f=fopen(file,"wb");
    assert(f && fwrite(fb,2,320*320,f)==320*320);
    fclose(f);
}
#ifdef XZ_BT
static unsigned deck_signature(unsigned elapsed)
{
    PanelView view={UI_OFF,0,68,0,12,0,elapsed,0,NULL,FACE_NEUTRAL};
    draw_panel(fb,&view);
    unsigned h=0;
    for (int i=0;i<320*320;i++) h=33u*h+fb[i];
    return h;
}

static void deck_test(void)
{
    /* Waiting and playback have distinct motion. A stalled or stopped
     * stream must park the arm and ignore stale meter data. */
    unsigned moving=deck_signature(0);
    assert(moving!=deck_signature(105));
    unsigned saved=panel_bands;
    panel_bands=0;
    assert(moving!=deck_signature(0));
    panel_moving=false;
    unsigned parked=deck_signature(0);
    assert(parked!=moving);
    panel_bands=saved;
    assert(deck_signature(315)==parked);
    panel_bt=2;
    assert(deck_signature(0)==parked);
    panel_bt=1;
    assert(deck_signature(0)!=deck_signature(170));
    panel_bt=3;
    panel_moving=true;
    bt_detail=true;
    assert(deck_signature(0)!=moving);
    bt_detail=false;
    wake_page=WK_SAY1;
    unsigned learn=deck_signature(0);
    bt_detail=true;
    assert(learn!=moving && deck_signature(0)==learn);
    bt_detail=false;
    wake_page=WK_OFF;
    puts("PASS turntable motion, spectrum, idle, pairing, diagnostics and learning priority");
}
#endif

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
    panel_moving=true;
    panel_bands=0x579b76ed;
    snapshot("playing");
    deck_test();
    bt_detail=true;
    snapshot("bt-detail");
    bt_detail=false;
    panel_moving=false;
    snapshot("bt-stalled");
    panel_moving=true;
    wake_page=WK_LISTEN;
    snapshot("wake-listen");
    panel_moving=false;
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
    PanelView ready={UI_READY,2,82,0,11,0,200,0,NULL,FACE_NEUTRAL};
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
        PanelView v={m,m<=UI_JOIN?0:2,42,0,25,645,950,0,NULL,FACE_NEUTRAL};
        panel_l=m==UI_LISTEN?286:0;
        panel_r=m==UI_LISTEN?243:0;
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
    uint32_t signatures[FACE_COUNT];
    for (unsigned i=0;i<FACE_COUNT;i++) {
        PanelView view={UI_SPEAK,2,86,0,21,18400,1740,0,"你好，今天过得怎么样？",i};
        if (i==FACE_LAUGHING) view.caption="再给你讲一个笑话吧！";
        if (i==FACE_SURPRISED) view.caption="哇，真没想到！";
        if (i==FACE_LOVING) view.caption="很高兴认识你！";
        if (i==FACE_COOL) view.caption="准备好了，出发！";
        if (i==FACE_SAD) view.caption="我在这里听你说。";
        if (i==FACE_ANGRY) view.caption="这也太过分了！";
        draw_panel(fb,&view);
        uint32_t sig=1;
        for (int j=46*320;j<185*320;j++) sig=sig*33u+fb[j];
        for (unsigned k=0;k<i;k++) assert(sig!=signatures[k]);
        signatures[i]=sig;
        char file[64];
        snprintf(file,sizeof file,"face-%s.rgb565",face_names[i]);
        FILE *img=fopen(file,"wb");
        assert(img && fwrite(fb,2,320*320,img)==320*320);
        fclose(img);
    }
    printf("PASS %d expression frames\n",FACE_COUNT);
    printf("PASS %d display states\n",UI_COUNT);
}
