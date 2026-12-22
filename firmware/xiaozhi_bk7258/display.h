/* Single owner of LCD SPI and keyboard I2C. The voice worker only publishes
 * state or a copied line of text and never waits for pixels to be sent. */
#pragma once
#include <stdio.h>
#include "panel_draw.h"
typedef struct { char text[384]; } Subtitle;
static beken_queue_t captions;
static beken_thread_t screen_task;
static _Atomic int ui_mode=UI_BOOT,ui_volume=8,ui_cancel,ui_wifi;
static _Atomic unsigned ui_level,frame_count,ui_keys,ui_errors,ui_bios,ui_light;
static _Atomic int ui_battery=-1;
static unsigned waiting_at,error_at;
static uint8_t panel_dma[960*8] __attribute__((aligned(32)));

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
    if(waiting_at && now-waiting_at>30000)waiting_at=0;
    if(error_at && now-error_at>2500)error_at=0;
    int m=error_at?UI_ERROR:listening?UI_LISTEN:speaking?UI_SPEAK:
        waiting_at?UI_WAIT:sid[0]?UI_READY:busy?UI_WS:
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
        uint8_t *out=panel_dma;
        for(unsigned j=0;j<8;j++){
            uint16_t *p=next+(y+j)*320+x0;
            for(unsigned i=0;i<w;i++,out+=3)pixel666(out,p[i]);
        }
        if(bk_spi_dma_write_bytes(SPI_ID_1,panel_dma,24*w)!=BK_OK)return -1;
        sent=1;
    }
    if(sent)frame_count++;
    return 0;
}
static void ui_command(const char *name)
{
    Command c={0};
    snprintf(c.op,sizeof c.op,"%s",name);
    if(rtos_push_to_queue(&commands,&c,0))pc_log("LCD KEY BUSY");
}
static void ui_press(unsigned key)
{
    int m=ui_mode;
    ui_keys++;
    if(key==0xb5 || key==0xb6){
        int level=(int)ui_light+(key==0xb5?16:-16);
        uint8_t actual=0;
        if(level<16)level=16;
        if(level>240)level=240;
        if(!pc_light(false,level,&actual))ui_light=actual;
        return;
    }
    if(m==UI_REC || m==UI_PLAY){
        if(key==0xb1 || key==0x82)ui_cancel=1;
        return;
    }
    if(key=='v' || key=='V')ui_command("down");
    if(key=='b' || key=='B')ui_command("up");
    if(key==0xb1)ui_command("stop");
    if(key==0x81 && m==UI_READY)ui_command("talk");
    if(key==0x81 && (m==UI_LISTEN || m==UI_WAIT || m==UI_SPEAK))ui_command("stop");
    if(m==UI_READY || m==UI_OFF || m==UI_WIFI || m==UI_ERROR){
        if(key==0x82 && m!=UI_READY)ui_command("check");
        if(key==0x83)ui_command("tone");
    }
}
static void display_worker(void *arg)
{
    (void)arg;
    uint16_t *next=pc_frame_alloc(320*320*2), *last=pc_frame_alloc(320*320*2);
    uint8_t ver=0,actual=0;
    if(!next || !last || pc_hw_setup() || pc_lcd_init() ||
        bk_spi_set_baud_rate(SPI_ID_1,26000000)!=BK_OK){
        ui_errors++;pc_log("LCD INIT FAILED");
        if(next)pc_frame_free(next);
        if(last)pc_frame_free(last);
        return;
    }
    if(!pc_keyboard_version(&ver)){
        ui_bios=ver;
        if(!pc_light(false,160,&actual))ui_light=actual;
    }
    Subtitle sub={0};
    unsigned start=pc_now(),message=start,draw=0,bat=start-6000,probe=start;
    int prev=-1,full=1,blink=0,oldvol=-1,oldbat=-2,charging=0,oldwifi=-1;
    int prevkey=-1;
    for(;;){
        unsigned now=pc_now();
        if(!ui_bios && now-probe>=3000){
            probe=now;
            if(!pc_keyboard_version(&ver)){
                ui_bios=ver;
                if(!pc_light(false,160,&actual))ui_light=actual;
            }
        }
        if(ui_bios && now-bat>=5000){
            pc_battery b;
            bat=now;
            if(!pc_read_battery(&b) && (b.percent || b.charging)){
                ui_battery=b.percent;charging=b.charging;
            }else{ui_battery=-1;charging=0;}
            oldbat=-2;
        }
        if(ui_bios){
            pc_key k;
            if(pc_keyboard_read(&k)){ui_bios=0;prevkey=-1;probe=now;}
            else if(k.state==PC_DOWN && prevkey!=k.code){prevkey=k.code;ui_press(k.code);}
            else if(k.state==PC_UP && prevkey==k.code)prevkey=-1;
        }
        now=pc_now();
        int changed=0;
        while(!rtos_pop_from_queue(&captions,&sub,0)){message=now;changed=1;}
        int m=ui_mode;
        if(m!=UI_WAIT && m!=UI_SPEAK && m!=UI_READY)sub.text[0]=0;
        if(sub.text[0] && now-message>12000){sub.text[0]=0;changed=1;}
        int eye=(now-start)%4200<135;
        int animate=m!=UI_OFF && m!=UI_WIFI && m!=UI_READY && m!=UI_ERROR;
        if(full || m!=prev || changed || eye!=blink || oldvol!=ui_volume ||
            oldbat!=ui_battery || oldwifi!=ui_wifi || ((animate || sub.text[0]) && now-draw>=105)){
            PanelView v={m,ui_wifi,ui_battery,charging,ui_volume,ui_level,now-start,(now-message)/2400,sub.text};
            if(m==UI_TONE)v.level=800;
            draw_panel(next,&v);
            if(ui_refresh(next,last,full)){
                ui_errors++;pc_log("LCD WRITE FAILED");full=1;pc_ms(200);continue;
            }
            uint16_t *p=last;last=next;next=p;
            if(full){pc_log("LCD 320x320 FIRST FRAME");ui_report();}
            full=0;draw=now;prev=m;blink=eye;oldvol=v.volume;oldbat=v.battery;oldwifi=v.wifi;
        }
        pc_ms(12);
    }
}
static void ui_start(void)
{
    if(rtos_init_queue(&captions,"subtitle",sizeof(Subtitle),4) ||
        rtos_create_thread(&screen_task,BEKEN_DEFAULT_WORKER_PRIORITY+1,"panel",display_worker,10240,NULL)){
        ui_errors++;
        pc_log("LCD TASK FAILED");
    }
}
