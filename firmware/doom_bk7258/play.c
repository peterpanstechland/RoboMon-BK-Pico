#include "port.h"
#include "picocalc.h"
#include <common/bk_include.h>
#include <os/os.h>
#include <driver/flash.h>
#include "bk_private/bk_cli.h"
#include <stdio.h>
#include <string.h>
#include <stdatomic.h>
#include "font.h"
#include "pipeline.h"

int panel_speed(unsigned hz);
void *port_alloc(int size){return pc_frame_alloc(size);}
void port_free(void *p){ if(p) pc_frame_free(p); }
uint64_t game_us(void){return pc_microseconds();}
int read_rom(unsigned addr,void *dst,unsigned bytes)
{
    static uint8_t bounce[4096] __attribute__((aligned(32)));
    uint8_t *out=dst;
    if(addr<0x400000 || addr>=0x7fa000 || bytes>0x7fa000-addr) return -1;
    while(bytes) {
        unsigned n=bytes>sizeof bounce?sizeof bounce:bytes;
        if(bk_flash_read_bytes(addr,bounce,n)!=BK_OK) return -1;
        memcpy(out,bounce,n);
        bytes-=n; out+=n; addr+=n;
    }
    return 0;
}
void game_print(const char *s)
{
    static char line[92];
    static unsigned n;
    while(*s){
        if(*s=='\n'||n==sizeof line-1){
            line[n]=0;
            if(n) pc_log(line);
            n=0;
        }
        if(*s>=32) line[n++]=*s;
        s++;
    }
}
static int lcd;
static void line(int y,uint16_t color,const char *s)
{
    static uint16_t buf[320*2];
    if(!lcd) return;
    unsigned len=strlen(s);
    if(len>26) len=26;
    for(int r=0;r<7;r++){
        memset(buf,0,sizeof buf);
        for(unsigned i=0;i<len;i++){
            const uint8_t *g=glyph(s[i]);
            for(int x=0;x<5;x++) if(g[x]&(1<<r)){
                int j=160-6*len+i*12+2*x;
                buf[j]=buf[j+1]=buf[320+j]=buf[321+j]=color;
            }
        }
        if(pc_lcd_blit(0,y+r*2,320,2,buf,640)) lcd=0;
    }
}
void game_abort(int code)
{
    char s[40];snprintf(s,sizeof s,"DOOM STOP %d / RESET",code);
    pc_log(s);line(146,0xf986,s);
    for(;;) pc_ms(500);
}
enum { ATTRACT=0, CORE=1, PANEL=2, PLAY=3, STATUS=4, SPEED=5, AUDIO=6, TEST=7, TONE=8, DOWN=9, UP=10 };
static _Atomic int operation=-1;
static int mode=-1,finished;
static uint64_t begin,last,rate_time,screen_us;
static uint64_t render_us,wait_us;
static unsigned frames,reloads,ticks,fast=1;
static uint8_t held[256];
static char result[44];
static void shell(char *out,int size,int argc,char **argv)
{
    (void)out; (void)size;
    static const char *commands[]={"demo","bench","lcd","play","status","speed","audio","test","tone","down","up"};
    if(argc==2) for(int i=0;i<11;i++) if(!strcmp(commands[i],argv[1])){
        atomic_store(&operation,i);
        return;
    }
    pc_log("doom demo|bench|lcd|play|status|speed|audio|test|tone|down|up");
}
static const struct cli_command gamecli={"doom","PicoCalc DOOM",shell};
static unsigned fps100(unsigned n,uint64_t us)
{
    return us?(unsigned)(((uint64_t)n*100000000u+us/2)/us):0;
}
void demo_start(void)
{
    if(!begin) begin=game_us();
    else ++reloads;
}
void demo_end(int n,int rt)
{
    (void)rt;
    unsigned count,tx,prep;
    frame_stats(&count,&tx,&prep);
    screen_us=tx+prep;
    uint64_t elapsed=game_us()-begin;
    unsigned rate=fps100(n,elapsed);
    char text[124];
    snprintf(result,sizeof result,"%s %u.%02u FPS / %d TICS",mode==CORE?"CPU":"LCD",rate/100,rate%100,n);
    snprintf(text,sizeof text,"DOOM DEMO1 %s / TIME %u MS / PRESENT %u MS / RELOADS %u / FRAMES %u",
             result,(unsigned)(elapsed/1000),(unsigned)(screen_us/1000),reloads,frames);
    pc_log(text);
    finished=1;
}
static void description(void)
{
    char msg[48];
    snprintf(msg,sizeof msg,"DOOM 1.9 / %s",mode==PLAY?"PLAY":mode==PANEL?"LCD BENCH":mode==CORE?"CPU BENCH":"DEMO1");
    line(12,0xfe08,msg);
    line(34,0xe71c,"F1 PLAY  F5 CPU  F6 LCD");
    line(272,0xe71c,"ARROWS  Z FIRE  X USE");
    line(294,0x77f7,"F3 MIX  F4 SFX  V/B VOL");
}
static void launch(int next)
{
    if(next==TEST){sound_test();return;}
    if(next==TONE){sound_probe();return;}
    if(next==DOWN || next==UP){
        char msg[28];
        snprintf(msg,sizeof msg,"J9 / VOLUME %d / 25",sound_gain(next==DOWN?-2:2));
        sync_panel();line(294,0x77f7,msg);pc_log(msg);return;
    }
    if(next==AUDIO){
        int m=sound_cycle();sync_panel();
        line(294,0x77f7,m==2?"F3 / MUSIC + FX":m?"F3 / EFFECTS ONLY":"F3 / MUTE");
        return;
    }
    sync_panel();
    if(next==SPEED){
        fast=!fast;
        if(panel_speed(fast?49000000:26000000)) pc_log("PANEL RATE ERROR");
        pc_log(fast?"PANEL 49M DMA":"PANEL 26M POLL");
        line(294,0x77f7,fast?"F2 / DMA":"F2 / COMPATIBLE");
        frame_reset();frames=0;rate_time=game_us();render_us=wait_us=0;
        return;
    }
    mode=next;
    finished=0;
    ticks=frames=reloads=0;
    frame_reset();
    begin=screen_us=render_us=wait_us=0;
    sound_suspend(mode==PANEL || mode==CORE);
    sound_map(0);
    memset(held,0,sizeof held);
    result[0]=0;
    description();
    game_launch(next);
    rate_time=last=game_us();
    pc_log(mode==CORE?"DOOM BENCH CPU":mode==PANEL?"DOOM BENCH LCD":mode==PLAY?"DOOM E1M1":"DOOM DEMO1");
}
static void status(void)
{
    char s[124];
    unsigned count,tx,prep;
    frame_stats(&count,&tx,&prep);
    unsigned rate=fps100(frames,game_us()-rate_time);
    snprintf(s,sizeof s,"DOOM MODE %d MAP %d TIC %d X %d / %u FRAMES / %u.%02u FPS / LCD %d",
             mode,game_map(),game_tic(),game_x(),frames,rate/100,rate%100,lcd);
    pc_log(s);
    if(count){
        snprintf(s,sizeof s,"PROFILE DMA %u DONE %u AVG US DRAW %u TX %u RGB %u WAIT %u KEY %u",fast,count,
            (unsigned)(render_us/count),tx/count,prep/count,(unsigned)(wait_us/count),key_poll_us());
        pc_log(s);
    }
    sound_report();
    if(finished) pc_log(result);
}
static unsigned translate(unsigned c)
{
    if(c>='A' && c<='Z') c+=32;
    switch(c){
    case 0xb1: return 27;
    case 0xb4: case 'a':return 0xac;
    case 0xb5: case 'w':return 0xad;
    case 0xb6: case 's':return 0xaf;
    case 0xb7: case 'd':return 0xae;
    case 'z': return 0x9d;
    case 'x': return 32;
    case 'c': return 0xb6;
    case 10: return 13;
    case 8: return 127;
    default: return c<128?c:0;
    }
}
static int keys(void)
{
    pc_key k;
    if(next_key(&k)) {
        for(int i=0;i<256;i++) if(held[i]){game_key(i,0);held[i]=0;}
        return -1;
    }
    if(!k.state) return -1;
    if(k.state==PC_DOWN) {
        switch(k.code) {
        case 0x81:return PLAY;
        case 0x82:return SPEED;
        case 0x83:return AUDIO;
        case 0x84:return TEST;
        case 0x85:return CORE;
        case 0x86:return PANEL;
        case 0x87:return ATTRACT;
        case 0x88:return TONE;
        case 0x89:case 'v':case 'V':return DOWN;
        case 0x90:case 0x8a:case 'b':case 'B':return UP;
        }
        if(finished || (mode==ATTRACT && (k.code==10 || k.code==13))) return PLAY;
        if((mode==PANEL || mode==CORE) && k.code==0xb1) return ATTRACT;
    }
    if(mode==PANEL || mode==CORE || finished) return -1;
    unsigned c=translate(k.code);
    if(c && held[c]!=(k.state!=PC_UP)){
        held[c]=(k.state!=PC_UP);game_key(c,held[c]);
    }
    return -1;
}
void pc_run(void)
{
    char s[84];
    pc_log("ROBOMON BK7258 / DOOM 1.9 / BOOT");
    /* The AP starts before external RAM setup on this SDK. Only engine.S
       uses this section in this build. Clear it after bk_init, before use. */
    extern unsigned char __psram_bss_start__,__psram_bss_end__;
    uintptr_t lo=(uintptr_t)&__psram_bss_start__,hi=(uintptr_t)&__psram_bss_end__;
    if(lo!=0x60f40000u || hi<=lo || hi>0x60fe0000u) game_abort(-7);
    memset((void *)lo,0,hi-lo);
    for(uintptr_t i=lo;i<hi;i+=4) if(*(volatile uint32_t *)i!=0) game_abort(-8);
    pc_log("GAME BSS CLEARED / R3.3");
    if(pc_hw_setup()) game_abort(-3);
    lcd=pc_lcd_init()==PC_OK;
    if(lcd && pc_lcd_fill(0,0,320,320,0)) lcd=0;
    uint8_t level=0,ver=0;
    int k=pc_keyboard_version(&ver);
    snprintf(s,sizeof s,"KEYBOARD %d BIOS %02X LCD %d",k,ver,lcd); pc_log(s);
    if(!k) pc_light(false,160,&level);
    line(120,0xfe08,"DOOM / SHAREWARE 1.9");
    line(152,0xe71c,"LOADING DOOM1.WAD");
    line(182,0x77f7,"FLASH TO PSRAM / 4 MB");
    uint64_t t=game_us();
    int e=load_wad();
    if(e) game_abort(e);
    snprintf(s,sizeof s,"IWAD CRC OK 4196020 BYTES / %u MS",(unsigned)((game_us()-t)/1000));
    pc_log(s);
    game_init();
    if(start_pipeline())game_abort(-11);
    sound_init();
    if(cli_register_command(&gamecli)) pc_log("DOOM CLI ERROR");
    if(panel_speed(49000000)) {fast=0;pc_log("LCD CLOCK DEFAULT");}
    launch(ATTRACT);
    for(;;){
        int next=atomic_exchange(&operation,-1);
        if(next==STATUS){status();next=-1;}
        if(next==-1) next=keys();
        if(next>=0) launch(next);
        if(finished){pc_ms(4);continue;}
        int bench=(mode==CORE || mode==PANEL);
        unsigned n=1;
        if(!bench){
            uint64_t now=game_us();
            n=(unsigned)((now-last)/28571);
            if(!n){pc_ms(2);continue;}
            if(n>8){n=8;last=now;} else last+=n*28571;
        }
        uint64_t a=game_us();
        while(n--){
            game_tick(!n);
            if(finished) break;
            ++ticks;
        }
        render_us+=game_us()-a;
        if(finished){
            line(34,0x77f7,result);
            line(294,0xfe08,"F1 PLAY / F7 DEMO");
            continue;
        }
        if(!bench)sound_map(game_map());
        if(mode!=CORE && lcd) {
            a=game_us();
            queue_frame(game_frame(),game_palette(),fast);
            wait_us+=game_us()-a;
        }
        ++frames;
        if(frames==1 || (bench && (ticks==101 || ticks==351 || ticks==1101 || ticks==5026)) ||
           (!bench && !(frames%240))) status();
        if(mode==CORE && !(frames%256)) pc_ms(1);
    }
}
