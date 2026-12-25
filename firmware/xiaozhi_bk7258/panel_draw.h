/* Framebuffer renderer shared by the board and the desktop snapshot test. */
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "panel_font.inc"
#include "ascii.inc"
#include "menu.h"
#include "emotion.h"

enum display_mode { UI_BOOT, UI_OFF, UI_JOIN, UI_WIFI, UI_WS, UI_READY, UI_LISTEN,
    UI_WAIT, UI_SPEAK, UI_REC, UI_PLAY, UI_TONE, UI_MIC, UI_ERROR, UI_COUNT };
typedef struct {
    int mode, wifi, battery, charging, volume, level;
    unsigned elapsed, page;
    const char *caption;
    unsigned emotion;
} PanelView;
static const char *const panel_titles[UI_COUNT]={
    "小智启动","离线待机","连接网络","等待服务","连接服务","小智就绪","正在聆听",
    "正在思考","正在回答","本地录音","录音回放","扬声器测试","双麦测试","请检查连接"};
static const char *const panel_hints[UI_COUNT]={
    "正在初始化音频","F2 双麦回听  F3 试音","正在连接网络","正在登记小智服务",
    "正在建立语音会话","F2 回听  F3 试音  F9 配网","说完后停顿片刻","等待小智回复",
    "可以直接说话打断","请说话，3 秒后自动回放","内置左右喇叭","左、右、左右同响",
    "正在读取麦克风电平","按 F9 检查网络"};
#define RGB16(r,g,b) ((((r)&248)<<8)|(((g)&252)<<3)|((b)>>3))
enum { INK=RGB16(9,12,24), WHITE=RGB16(243,246,255), GRAY=RGB16(166,182,204),
       FAINT=RGB16(45,56,82), GRID=RGB16(18,23,41), STEEL=RGB16(100,120,154),
       EDGE=RGB16(207,220,242), MINT=RGB16(60,242,200), LIME=RGB16(185,251,80),
       ORANGE=RGB16(255,186,81), CORAL=RGB16(255,91,84), BLUE=RGB16(109,196,255) };
static uint16_t *canvas;
static void box(int x,int y,int w,int h,uint16_t c)
{
    if(x<0 || y<0 || w<=0 || h<=0 || x+w>320 || y+h>320)return;
    for(int j=0;j<h;j++){
        uint16_t *p=canvas+(y+j)*320+x;
        for(int i=0;i<w;i++)p[i]=c;
    }
}
static void pixel_text(int x,int y,const char *s,int scale,uint16_t color)
{
    for(;*s;s++,x+=scale*6){
        const uint8_t *g=glyph((uint8_t)*s);
        for(int i=0;i<5;i++)for(int j=0;j<7;j++)
            if(g[i]&(1<<j))box(x+i*scale,y+j*scale,scale,scale,color);
    }
}
static unsigned next_rune(const char **src)
{
    const uint8_t *p=(const uint8_t*)*src;
    unsigned c=*p++;
    if(c>=128){
        int n=c<194 || c>244?0:c<224?1:c<240?2:3;
        if(!n)c='?';
        else c&=0x7f>>(n+1);
        while(n--){
            if((*p&192)!=128){c='?';break;}
            c=(c<<6)|(*p++&63);
        }
        if(c>65535)c='?';
    }
    *src=(const char*)p;
    return c<32?' ':c;
}
static int cell_width(unsigned c,int sz){return c<128?sz/2+1:sz;}
static const uint8_t *symbol(unsigned cp,int sz)
{
    const uint16_t *table=sz==16?small_code:large_code;
    int a=0,b=sz==16?sizeof small_code/2:sizeof large_code/2;
    while(a<b){
        int m=(a+b)/2;
        if(table[m]==cp)return sz==16?small_data[m]:large_data[m];
        if(cp<table[m])b=m;else a=m+1;
    }
    return sz==16?small_data['?'-32]:NULL;
}
static void caption(int center,int top,int sz,uint16_t fg,const char *p,const char *end)
{
    const char *q=p;
    int w=0;
    while(q<end)w+=cell_width(next_rune(&q),sz);
    int x=center-w/2;
    uint16_t colors[]={INK,0,0,fg};
    for(int i=1;i<3;i++){
        unsigned r=(((INK>>11)*(3-i)+(fg>>11)*i)/3);
        unsigned g=((((INK>>5)&63)*(3-i)+((fg>>5)&63)*i)/3);
        unsigned b=(((INK&31)*(3-i)+(fg&31)*i)/3);
        colors[i]=(r<<11)|(g<<5)|b;
    }
    while(p<end){
        unsigned c=next_rune(&p);
        const uint8_t *bits=symbol(c,sz);
        int step=cell_width(c,sz),left=x-(sz-step)/2;
        if(bits && left>=0 && left+sz<=320 && top>=0 && top+sz<=320){
            for(int j=0;j<sz;j++)for(int k=0;k<sz;k++){
                int i=j*sz+k;
                /* 16 px glyphs are 1 bit. Larger titles stay 2 bit. */
                int ink=sz==16?(((bits[i>>3]>>(i&7))&1)?3:0):((bits[i>>2]>>((i&3)*2))&3);
                if(ink)canvas[(top+j)*320+left+k]=colors[ink];
            }
        }
        x+=step;
    }
}
static void phrase(int x,int y,int sz,uint16_t color,const char *s)
{
    caption(x,y,sz,color,s,s+strlen(s));
}
static void left_text(int x,int y,int sz,uint16_t color,const char *s)
{
    const char *q=s;
    int w=0;
    while(*q)w+=cell_width(next_rune(&q),sz);
    caption(x+w/2,y,sz,color,s,s+strlen(s));
}
static Menu menu;
static unsigned panel_retry;
static Preferences panel_prefs;
static unsigned panel_ch,panel_l,panel_r,panel_flash;
static const NetworkView *panel_net;
static const char *panel_link;
#ifdef XZ_BT
static unsigned panel_monitor,panel_paused;
static unsigned panel_bt,panel_hz,panel_seconds,panel_frames,panel_drops,panel_peak;
#include "wake_ui.h"
#include "bt_bands.h"
static unsigned panel_bands;
static bool panel_moving,bt_detail;
#endif
static const char *fit_line(const char *s)
{
    int width=0;
    while(*s){
        const char *p=s;
        width+=cell_width(next_rune(&s),16);
        if(width>286)return p;
    }
    return s;
}
static void subtitles(const char *s,unsigned page)
{
    const char *a=s;
    for(unsigned n=0;n<page && *a;n++){
        const char *next=fit_line(fit_line(a));
        if(!*next)break;
        a=next;
    }
    const char *b=fit_line(a);
    caption(160,*b?224:234,16,EDGE,a,b);
    if(*b)caption(160,245,16,EDGE,b,fit_line(b));
}
#include "avatar.h"

static void cut_box(int x,int y,int w,int h,int radius,unsigned color)
{
    for(int j=0;j<h;j++){
        int edge=j<h-1-j?j:h-1-j;
        int inset=radius>edge?radius-edge:0;
        box(x+inset,y+j,w-2*inset,1,color);
    }
}
static void keycap(int x,const char *key,const char *name,unsigned accent)
{
    cut_box(x,282,34,24,4,accent);
    pixel_text(x+6,287,key,2,accent==FAINT?WHITE:INK);
    phrase(x+57,286,16,WHITE,name);
}
static void volume_bar(const PanelView *v,unsigned color)
{
    pixel_text(200,287,"V/B",2,GRAY);
    for(int j=0;j<5;j++)box(245+5*j,298-3*j,3,4+3*j,v->volume>5*j?color:FAINT);
    char n[12];
    snprintf(n,sizeof n,"%02d",v->volume);
    pixel_text(281,287,n,2,WHITE);
}
static void footer(void)
{
    box(0,273,320,47,GRID);
    box(0,273,320,1,FAINT);
}
#ifdef XZ_BT
static void topbar(const PanelView *v,unsigned color);
#include "bt_draw.h"
#endif
static void topbar(const PanelView *v,unsigned color)
{
    cut_box(14,11,27,20,4,color);
    pixel_text(16,14,">_",2,INK);
    pixel_text(49,14,"ROBOMON",2,WHITE);
#ifdef XZ_BT
    if (panel_bt) bt_mark(199,21,1,color);
    else
#endif
    {
        for(int i=0;i<3;i++) {
            box(191+i*6,24-i*5,4,4+i*5,v->wifi==2?MINT:STEEL);
        }
        if(v->wifi!=2)
            for(int i=0;i<15;i++) box(191+i,14+i,3,3,v->wifi==1?ORANGE:CORAL);
    }
    char n[12];
    if(v->battery<0) strcpy(n,"--");
    else snprintf(n,sizeof n,"%d%%",v->battery);
    pixel_text(268-(int)strlen(n)*12,14,n,2,WHITE);
    cut_box(275,13,26,16,2,GRAY);
    box(277,15,22,12,INK);box(302,18,3,6,GRAY);
    if(v->battery>=0)box(279,17,(18*v->battery+50)/100,8,v->battery<15?CORAL:MINT);
    if(v->charging)pixel_text(282,14,"+",2,WHITE);
}
#include "menu_draw.h"
static void draw_panel(uint16_t *pixels,const PanelView *v)
{
    canvas=pixels;
    const int m=v->mode;
    unsigned mood=m==UI_SPEAK || m==UI_WAIT?v->emotion:FACE_NEUTRAL;
    if (mood>=FACE_COUNT) mood=FACE_NEUTRAL;
    if (!mood && m==UI_WAIT) mood=FACE_THINKING;
    unsigned color=face_color(mood,m);
    box(0,0,320,320,INK);
#ifdef XZ_BT
    if (panel_bt) { draw_bt(v); return; }
#endif
    topbar(v,menu.page?MINT:color);
#ifdef XZ_BT
    if (menu.page==WAKE_SETUP && call_ui.training) {
        draw_enrollment(wake_page,true);
        return;
    }
#endif
    if (menu.page) { draw_menu(); return; }
    avatar(v,mood,color);
    phrase(160,191,28,WHITE,panel_titles[m]);
    int dist=(int)strlen(panel_titles[m])/3*14+13;
    for (int side=-1;side<=1;side+=2) {
        for (int i=0;i<3;i++)
            for (int j=0;j<10;j++)
                box(159+side*(dist+6*i)+2-j/3,201+j,3,1,shade(color,32-10*i));
    }
    if (m==UI_PLAY || m==UI_TONE || m==UI_LISTEN) {
        char line[48];
        if (m==UI_PLAY) snprintf(line,sizeof line,"CH%u   RMS %u / %u",panel_ch,panel_l,panel_r);
        else if (m==UI_TONE) snprintf(line,sizeof line,"%s",panel_ch==1?"左声道":panel_ch==2?"右声道":"左右同响");
        else snprintf(line,sizeof line,"MIC 1  %u    MIC 2  %u",panel_l,panel_r);
        if (m == UI_LISTEN && panel_retry) {
            phrase(160,224,16,ORANGE,"没收到识别结果，请再说一次");
            phrase(160,245,16,GRAY,"Esc 结束对话");
#ifdef XZ_BT
        } else if (m == UI_LISTEN) {
            phrase(160,224,16,EDGE,line);
            phrase(160,245,16,GRAY,"可以说“进入蓝牙音箱”");
#endif
        } else phrase(160,234,16,EDGE,line);
#ifdef XZ_BT
    } else if (m==UI_READY && panel_monitor) {
        phrase(160,224,16,MINT,"本地唤醒监听中");
        phrase(160,245,16,GRAY,"说出唤醒词，看到聆听再提问");
#endif
    } else if (v->caption && v->caption[0]) subtitles(v->caption,v->page);
    else if (m==UI_SPEAK && panel_prefs.barge==3) phrase(160,234,16,GRAY,"按 Esc 停止播报");
#ifdef XZ_BT
    else if (m==UI_READY && panel_paused)
        phrase(160,234,16,ORANGE,"唤醒暂停  ·  F4 检查设置");
    else if (m==UI_OFF || m==UI_READY)
        phrase(160,234,16,GRAY,m==UI_OFF?"F2 回听  F3 试音  F5 蓝牙":"F5 蓝牙音箱  F9 配网");
#endif
    else phrase(160,234,16,GRAY,panel_hints[m]);
    footer();
    if(m==UI_REC || m==UI_PLAY || m==UI_TONE || m==UI_MIC) keycap(14,"F2","取消",color);
    else if(m==UI_READY) keycap(14,"F1","对话",color);
    else if(m==UI_LISTEN) keycap(14,"F1","发送",color);
    else if(m==UI_SPEAK||m==UI_WAIT) keycap(14,"F1","停止",color);
    else if(m!=UI_BOOT) keycap(14,"F9","配网",color);
    if(m==UI_READY || m==UI_OFF || m==UI_WIFI || m==UI_ERROR) keycap(105,"F4","设置",FAINT);
#ifdef XZ_BT
    if (m==UI_LISTEN || m==UI_WAIT || m==UI_SPEAK) keycap(105,"F5","蓝牙",FAINT);
#endif
    volume_bar(v,color);
}
