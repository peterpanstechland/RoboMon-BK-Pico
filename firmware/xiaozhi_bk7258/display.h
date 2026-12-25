/* Single owner of LCD SPI and keyboard I2C. The voice worker only publishes
 * state or a copied line of text and never waits for pixels to be sent. */
#pragma once
#include <stdio.h>
#include "panel_draw.h"
#include "prefs.h"
static atomic_flag network_guard = ATOMIC_FLAG_INIT;
static NetworkView published_net, lcd_net;
static bool network_dirty;
static _Atomic unsigned ui_follow=1, ui_kbd, ui_store_error;
typedef struct { char text[384]; } Subtitle;
static beken_queue_t captions;
static beken_thread_t screen_task;
static _Atomic int ui_mode=UI_BOOT,ui_volume=12,ui_wifi;
static _Atomic bool ui_cancel;
static _Atomic unsigned ui_left,ui_right,ui_channel,ui_profile=2;
static _Atomic unsigned ui_level,frame_count,ui_keys,ui_errors,ui_bios,ui_light;
static _Atomic int ui_battery=-1,ui_pin;
static unsigned waiting_at,error_at;
static _Atomic int link_rev;
static char password_entry[64];
static unsigned edit_at;
#ifdef XZ_BT
static _Atomic unsigned ui_bt;
#endif
static _Atomic bool use_mqtt;
static void ui_transport(const char *name)
{
    use_mqtt = name && !strcmp(name,"MQTT");
    link_rev++;
}
static uint8_t panel_strip[960*8] __attribute__((aligned(32)));
/* A live keyboard must be able to cancel an online microphone session. */
static _Atomic unsigned panel_beat, panel_step, panel_force, panel_bad;

static void panel_progress(unsigned step)
{
    panel_step = step;
    panel_beat = pc_now();
}

static unsigned panel_age(void)
{
    unsigned then = panel_beat;
    return then ? pc_now() - then : 0;
}

static void ui_text(const char *line)
{
    if(!captions)return;
    Subtitle sub={0};
    size_t n=strlen(line);
    if(n>=sizeof sub.text){
        n=sizeof sub.text-1;
        while(n && ((unsigned char)line[n]&192)==128)n--;
    }
    memcpy(sub.text,line,n);
    if(rtos_push_to_queue(&captions,&sub,0)){
        Subtitle obsolete;
        rtos_pop_from_queue(&captions,&obsolete,0);
        rtos_push_to_queue(&captions,&sub,0);
    }
}
static void ui_state(void)
{
    unsigned now=pc_now();
    int link=rm_wifi_state();
    ui_wifi=link;
    if(error_at && now-error_at>2500)error_at=0;
    int m=error_at?UI_ERROR:listening?UI_LISTEN:speaking?UI_SPEAK:
        waiting_at?UI_WAIT:(sid[0] || (channel_idle && !talk_pending))?UI_READY:busy?UI_WS:
        link==RM_WIFI_UP?UI_WIFI:link==RM_WIFI_JOIN?UI_JOIN:
        link==RM_WIFI_FAIL?UI_ERROR:UI_OFF;
    if(m!=ui_mode)ui_mode=m;
}
static void ui_report(void)
{
    char s[140];
    snprintf(s,sizeof s,"LCD 320x320 MODE %d FRAMES %u ERR %u BIOS %02x KEYS %u BAT %d LIGHT %u VOL %d",
        ui_mode,frame_count,ui_errors,ui_bios,ui_keys,ui_battery,ui_light,ui_volume);
    pc_log(s);
    snprintf(s, sizeof s, "PANEL STEP %u AGE %u", (unsigned)panel_step, panel_age());
    pc_log(s);
    snprintf(s,sizeof s,"SPI FIFO %u END %u BAD %u",
             (unsigned)panel_fifo_timeout, (unsigned)panel_finish_timeout, (unsigned)panel_bad);
    pc_log(s);
}
/* RGB666, change bounds calculated per eight-row strip. Always flush the whole
 * first screen. Use the crystal clock so SPI cannot change the I2S audio PLL. */
static int ui_refresh(uint16_t *next,uint16_t *last,int full)
{
    int sent=0;
    for(unsigned y=0;y<320;y+=8){
        unsigned x0=320,x1=0;
        for(unsigned j=0;j<8;j++){
            unsigned base=(y+j)*320;
            unsigned l=0,r=320;
            if(!full){
                if(!memcmp(last+base,next+base,640))continue;
                while(l<320 && last[base+l]==next[base+l])l++;
                while(r>l && last[base+r-1]==next[base+r-1])r--;
            }
            if(l<x0)x0=l;
            if(r>x1)x1=r;
        }
        if(x0>=x1)continue;
        unsigned w=x1-x0;
        if(window(x0,y,w,8))return -1;
        uint8_t *out=panel_strip;
        for(unsigned j=0;j<8;j++){
            uint16_t *p=next+(y+j)*320+x0;
            for(unsigned i=0;i<w;i++,out+=3)pixel666(out,p[i]);
        }
        if(pc_lcd_tx(panel_strip,24*w)!=PC_OK)return -1;
        sent=1;
    }
    if(sent)frame_count++;
    return 0;
}
static bool ui_submit(const char *op,const char *param,const char *key)
{
    Command c={0};
    snprintf(c.op,sizeof c.op,"%s",op);
    if(param)snprintf(c.param,sizeof c.param,"%s",param);
    if(key)snprintf(c.key,sizeof c.key,"%s",key);
    int result = rtos_push_to_queue(&commands,&c,0);
    if(result)pc_log("LCD KEY BUSY");
    scrub(&c,sizeof c);
    return !result;
}
static void ui_command(const char *name){ui_submit(name,NULL,NULL);}
static void brightness(bool keyboard, int direction)
{
    unsigned old = keyboard ? ui_kbd : ui_light;
    unsigned value = step_setting(keyboard ? XZ_KEYS : XZ_LCD,old,direction);
    uint8_t actual = 0;
    if (pc_light(keyboard,value,&actual)) {
        menu.notice = "背光设置失败";
        return;
    }
    if (keyboard) ui_kbd = actual;
    else ui_light = actual;
}

static void ui_press(unsigned key)
{
    int m = ui_mode;
    ui_keys++;
    edit_at = pc_now();
#ifdef XZ_BT
    if (ui_bt) {
        if (key==K_ESC || key==F5_KEY) ui_command("btoff");
        if (key==F6_KEY) ui_command("btlearn");
        if (key==F7_KEY) ui_command("btclear");
        if (key==F8_KEY && ui_bt!=5 && !bt_learning(wake_page))
            bt_detail=!bt_detail;
        if (key=='b' || key=='B') ui_command("up");
        if (key=='v' || key=='V') ui_command("down");
        return;
    }
    if (key==F5_KEY && !menu.page &&
        (m==UI_OFF || m==UI_WIFI || m==UI_READY || m==UI_ERROR ||
         m==UI_LISTEN || m==UI_WAIT || m==UI_SPEAK)) {
        ui_command("btkey");
        return;
    }
#endif
    if (m == UI_REC || m == UI_PLAY || m == UI_MIC || m == UI_TONE) {
        if (key == K_ESC || key == F2_KEY) ui_cancel = true;
        return;
    }
    if (menu.page) {
#ifdef XZ_BT
        if (menu.page==WAKE_SETUP && (call_ui.training || call_ui.request==CALL_LEARN)) {
            if (key==K_ESC || key==F4_KEY) call_ui.request=CALL_CANCEL;
            return;
        }
#endif
        unsigned old_page=menu.page;
        unsigned action = menu_key(&menu,&lcd_net,password_entry,key);
#ifdef XZ_BT
        if (old_page==SETUP && menu.page==WAKE_SETUP) call_ui.notice=CN_NONE;
        if (action>=CALL_LEARN) {
            if (action!=CALL_CANCEL || call_ui.training) call_ui.request=action;
            return;
        }
#else
        (void)old_page;
#endif
        if (action == ADJUST) {
            int inc = key == K_RIGHT || key == 'b' || key == 'B';
            int dir = inc ? 1 : -1;
            switch (menu.row) {
            case XZ_VOL: ui_command(inc ? "up" : "down"); break;
            case XZ_PROFILE: ui_profile = step_setting(XZ_PROFILE,ui_profile,dir); break;
            case XZ_GATE: barge_set(step_setting(XZ_GATE,barge_get(),dir)); break;
            case XZ_FOLLOW: ui_follow = inc; break;
            case XZ_LCD: case XZ_KEYS: brightness(menu.row==XZ_KEYS,dir); break;
            }
        } else if (action != NOOP) {
            static const char *const names[] = {"","","scan","config","rejoin","forget","wifi","leave"};
            if (ui_submit(names[action],action==JOIN?menu.name:NULL,
                          action==JOIN?password_entry:NULL)) {
                scrub(password_entry,sizeof password_entry);
                menu.typed = 0;
                if (action != LEAVE) switch_page(&menu,PROGRESS);
            } else menu.notice = "设备忙，请再试";
        }
        return;
    }
    if (key == K_UP || key == K_DOWN) { brightness(false,key==K_UP?1:-1); return; }
    if (key == 'v' || key == 'V') ui_command("down");
    if (key == 'b' || key == 'B') ui_command("up");
    if (key == K_ESC) {
        if (m==UI_JOIN || lcd_net.state==NW_RETRY) ui_command("leave");
        else ui_command("stop");
        return;
    }
    if (key == F1_KEY && (m==UI_READY || m==UI_WIFI || m==UI_WS)) ui_command("talk");
    if (key == F1_KEY && m==UI_LISTEN) ui_command("finish");
    if (key == F1_KEY && (m==UI_WAIT || m==UI_SPEAK)) ui_command("stop");
    if (m==UI_LISTEN || m==UI_SPEAK || m==UI_WAIT || m==UI_BOOT) return;
    if (key == F4_KEY) switch_page(&menu,SETUP);
    if (key == F9_KEY) switch_page(&menu,lcd_net.state==NW_PHONE?PROGRESS:WIFI_MENU);
    if (key == F2_KEY && m!=UI_JOIN && m!=UI_WS) ui_command("check");
    if (key == F3_KEY && m!=UI_JOIN && m!=UI_WS) ui_command("tone");
}

static void poll_menu(unsigned now)
{
    if (!atomic_flag_test_and_set(&network_guard)) {
        if (published_net.generation != lcd_net.generation) {
            lcd_net = published_net;
            ++menu.revision;
            if (menu.page == PROGRESS && lcd_net.state == NW_LIST)
                switch_page(&menu,ACCESS_POINTS);
            if (lcd_net.state == NW_PHONE && menu.page == HOME)
                switch_page(&menu,PROGRESS);
        }
        atomic_flag_clear(&network_guard);
    }
    if ((menu.page==KEY_EDIT || menu.page==NAME_EDIT) && now-edit_at > 90000) {
        scrub(password_entry,sizeof password_entry);
        menu.typed = 0;
        switch_page(&menu,WIFI_MENU);
    }
}

static void restore_lights(void)
{
    uint8_t actual;
    if (!pc_light(false,ui_light,&actual)) ui_light = actual;
    if (!pc_light(true,ui_kbd,&actual)) ui_kbd = actual;
}
static void display_worker(void *arg)
{
    (void)arg;
    uint16_t *next=pc_frame_alloc(320*320*2), *last=pc_frame_alloc(320*320*2);
    uint8_t ver=0;
    if(!next || !last || pc_hw_setup() || panel_bus_init() || pc_lcd_init() ||
        bk_spi_set_baud_rate(SPI_ID_1,26000000)!=BK_OK){
        ui_errors++;pc_log("LCD INIT FAILED");
        if(next)pc_frame_free(next);
        if(last)pc_frame_free(last);
        return;
    }
    if(!pc_keyboard_version(&ver)){
        ui_bios=ver;
        restore_lights();
    }
    Subtitle sub={0};
    unsigned start=pc_now(),message=start,draw=0,bat=start-6000,probe=start;
    int prev=-1,full=1,blink=0,oldvol=-1,oldbat=-2,charging=0,oldwifi=-1;
    int prevkey=-1,oldlink=-1;
    unsigned oldface=FACE_NEUTRAL;
#ifdef XZ_BT
    unsigned last_media=0,last_deck=0,bands_seen=0;
    bool old_detail=false;
#endif
    unsigned oldmenu=0,oldchan=0,oldstore=0;
    for(;;){
        unsigned now=pc_now();
        panel_progress(1);
        poll_menu(now);
        if(!ui_bios && now-probe>=3000){
            probe=now;
            if(!pc_keyboard_version(&ver)){
                ui_bios=ver;
                restore_lights();
            }
        }
        if(ui_bios && now-bat>=5000){
            pc_battery b;
            bat=now;
            if(!pc_read_battery(&b)){
                ui_battery=b.percent;charging=b.charging;
            }else{ui_battery=-1;charging=0;}
            oldbat=-2;
        }
        if(ui_bios){
            panel_progress(2);
            pc_key k;
            if(pc_keyboard_read(&k)){ui_bios=0;prevkey=-1;probe=now;}
            else if(k.state==PC_DOWN && prevkey!=k.code){prevkey=k.code;ui_press(k.code);}
            else if(k.state==PC_UP && prevkey==k.code)prevkey=-1;
        }
        now=pc_now();
        if (panel_force) full=1;
        int changed=0;
        while(!rtos_pop_from_queue(&captions,&sub,0)){message=now;changed=1;}
        int m=ui_mode;

        if(!ui_pin && m!=UI_WAIT && m!=UI_SPEAK && m!=UI_READY)sub.text[0]=0;
        if(sub.text[0] && !ui_pin && now-message>12000){sub.text[0]=0;changed=1;}
        unsigned mood=(m==UI_SPEAK || m==UI_WAIT)?ui_emotion:FACE_NEUTRAL;
        int eye=(now-start)%4200>=4060;
        int animate=m!=UI_OFF && m!=UI_WIFI && m!=UI_READY && m!=UI_ERROR;
#ifdef XZ_BT
        if (ui_bt && menu.page) {
            scrub(password_entry,sizeof password_entry);
            menu.typed=0;
            switch_page(&menu,HOME);
        }
        if (!ui_bt || ui_bt==5 || bt_learning(wake_page)) bt_detail=false;
        if (old_detail!=bt_detail || ui_bt!=panel_bt ||
            (ui_bt && now-draw>=(ui_bt==3 && !bt_detail?105u:200u)))
            changed=1;
        if (menu.page==WAKE_SETUP && now-draw>=140) changed=1;
        if (panel_monitor!=call_ui.monitor || panel_paused!=call_ui.paused) changed=1;
#endif
        if(full || m!=prev || changed || mood!=oldface || eye!=blink || oldvol!=ui_volume ||
            oldbat!=ui_battery || oldwifi!=ui_wifi || menu.revision!=oldmenu || ui_channel!=oldchan ||
            ui_store_error!=oldstore || link_rev!=oldlink ||
            ((animate || sub.text[0]) && now-draw>=105)){
            PanelView v={m,ui_wifi,ui_battery,charging,ui_volume,ui_level,now-start,(now-message)/2400,sub.text,mood};
            if(m==UI_TONE)v.level=800;
            panel_prefs=(Preferences){2,ui_volume,ui_profile,barge_get(),ui_follow,ui_light,ui_kbd};
            panel_link=use_mqtt?"MQTT":"WS";
            panel_net=&lcd_net;
            panel_l=ui_left;
            panel_r=ui_right;
            panel_ch=ui_channel;
            panel_flash=ui_store_error;
            panel_retry=ui_retry;
#ifdef XZ_BT
            panel_monitor=call_ui.monitor;
            panel_paused=call_ui.paused;
            unsigned previous_bt=panel_bt;
            panel_bt=ui_bt;
            panel_hz=rm_speaker_rate();
            panel_seconds=rm_speaker_seconds();
            unsigned frames=rm_speaker_frames();
            if (panel_bt==3 && (previous_bt!=3 || frames!=panel_frames)) last_media=now;
            panel_moving=panel_bt==3 && frames && now-last_media<400;
            panel_bands=panel_moving?bt_spectrum():0;
            panel_frames=frames;
            panel_drops=rm_speaker_drops();
            panel_peak=rm_peak();
#endif
            panel_progress(3);
            draw_panel(next,&v);
            panel_progress(4);
            if(ui_refresh(next,last,full)){
                ui_errors++;
                panel_bad++;
                if (panel_bad == 1) pc_log("LCD WRITE FAILED");
                full=1;
                pc_ms(40);
                continue;
            }
            panel_bad=0;
#ifdef XZ_BT
            old_detail=bt_detail;
            if (!panel_moving) bands_seen=0;
            if (panel_bands && !bands_seen && !bt_detail) {
                pc_log("DECK BANDS LIVE");
                bands_seen=1;
            }
            unsigned deck=panel_bt?panel_bt+(bt_detail?10:0):0;
            if (deck!=last_deck) {
                char status[32];
                snprintf(status,sizeof status,"DECK LCD %u",deck);
                pc_log(status);
                last_deck=deck;
            }
#endif
            if (mood!=oldface) {
                char status[28];
                snprintf(status,sizeof status,"FACE LCD %u",mood);
                pc_log(status);
                oldface=mood;
            }
            uint16_t *p=last;last=next;next=p;
            if(prev < 0){pc_log("LCD 320x320 FIRST FRAME");ui_report();}
            full=0;draw=now;prev=m;blink=eye;oldvol=v.volume;oldbat=v.battery;oldwifi=v.wifi;
            oldmenu=menu.revision;oldchan=panel_ch;oldlink=link_rev;oldstore=panel_flash;
        }
        panel_progress(5);
        pc_ms(12);
    }
}
static void ui_start(void)
{
    if(rtos_init_queue(&captions,"subtitle",sizeof(Subtitle),4) ||
        rtos_create_thread(&screen_task,BEKEN_DEFAULT_WORKER_PRIORITY+1,"panel",display_worker,16384,NULL)){
        ui_errors++;
        pc_log("LCD TASK FAILED");
    }
}
