/* Framebuffer renderer shared by the board and the desktop snapshot test. */
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "panel_font.inc"
#include "ascii.inc"
#include "menu.h"

enum display_mode { UI_BOOT, UI_OFF, UI_JOIN, UI_WIFI, UI_WS, UI_READY, UI_LISTEN,
    UI_WAIT, UI_SPEAK, UI_REC, UI_PLAY, UI_TONE, UI_MIC, UI_ERROR, UI_COUNT };
typedef struct {
    int mode, wifi, battery, charging, volume, level;
    unsigned elapsed, page;
    const char *caption;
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
enum { INK=RGB16(5,12,18), WHITE=RGB16(235,247,243), GRAY=RGB16(148,178,183),
       FAINT=RGB16(36,58,68), GRID=RGB16(20,37,47), STEEL=RGB16(107,144,159),
       EDGE=RGB16(190,214,220), MINT=RGB16(73,249,200), LIME=RGB16(183,250,87),
       ORANGE=RGB16(255,183,77), CORAL=RGB16(255,108,89), BLUE=RGB16(97,203,255) };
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
#include "bt_draw.h"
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
    caption(160,*b?221:231,16,EDGE,a,b);
    if(*b)caption(160,242,16,EDGE,b,fit_line(b));
}
/* Symmetric clipped facets drawn in mask coordinates, positive x points right. */
static void facet(int y,int h,int l0,int r0,int l1,int r1,uint16_t c)
{
    for(int i=0;i<h;i++){
        int l=(l0*(h-i)+l1*i+h/2)/h,r=(r0*(h-i)+r1*i+h/2)/h;
        box(160+l,55+y+i,r-l,1,c);
        box(160-r,55+y+i,r-l,1,c);
    }
}
static void mask_icon(unsigned tick,unsigned accent,int active)
{
    facet(1,19,66,66,47,66,WHITE);
    facet(20,18,47,66,31,50,WHITE);
    facet(38,8,31,50,39,42,STEEL);
    facet(44,16,63,63,47,63,EDGE);
    facet(60,18,47,63,47,47,STEEL);
    facet(76,19,63,63,44,63,WHITE);
    facet(95,17,44,63,27,46,WHITE);
    facet(112,15,27,46,27,31,STEEL);
    facet(13,17,0,23,0,40,WHITE);
    facet(30,11,0,40,0,40,WHITE);
    facet(41,11,0,40,0,51,WHITE);
    facet(52,23,0,51,0,51,WHITE);
    facet(75,7,0,51,0,44,EDGE);
    facet(82,10,0,44,0,44,EDGE);
    facet(92,11,0,44,0,31,EDGE);
    facet(103,7,0,31,0,31,EDGE);
    facet(110,16,0,31,0,15,EDGE);
    facet(126,5,0,15,0,0,STEEL);
    /* Terminal mark and slotted jaw. */
    for(int j=0;j<18;j++)box(144+(j<9?j:17-j),77+j,6,1,INK);
    box(162,90,14,5,INK);
    box(157,158,6,29,INK);
    facet(103,29,14,19,14,19,INK);
    facet(85,12,0,2,0,9,INK);
    facet(97,3,0,9,5,9,INK);
    /* Dark angled sockets with a short blink. */
    facet(53,13,37,37,8,37,INK);
    facet(66,7,8,37,8,37,INK);
    facet(73,10,8,37,18,27,INK);
    int blink=tick%4200<135;
    if(blink)facet(67,3,12,33,12,33,accent);
    else{
        facet(60,9,33,33,12,33,accent);
        facet(69,active?6:3,12,33,15,30,accent);
        facet(active?75:72,4,15,30,19,26,accent);
    }
}
static void keycap(int x,const char *key,const char *name)
{
    box(x,281,34,24,FAINT);
    box(x+1,282,32,22,GRID);
    pixel_text(x+6,286,key,2,WHITE);
    phrase(x+56,285,16,EDGE,name);
}
#include "menu_draw.h"
static void draw_panel(uint16_t *pixels,const PanelView *v)
{
    canvas=pixels;
    const int m=v->mode;
    unsigned t=v->elapsed;
    unsigned color=m==UI_ERROR?CORAL:m==UI_LISTEN||m==UI_REC?MINT:
        m==UI_WAIT||m==UI_JOIN||m==UI_WS?ORANGE:
        m==UI_SPEAK||m==UI_PLAY||m==UI_TONE?BLUE:LIME;
    box(0,0,320,320,INK);
    box(16,12,26,20,color);
    pixel_text(18,15,">_",2,INK);
    pixel_text(51,15,"ROBOMON",2,WHITE);
    for(int j=0;j<3;j++)box(176+j*6,24-j*5,4,5+j*5,v->wifi==2?MINT:STEEL);
    if(v->wifi!=2)for(int i=0;i<15;i++)box(176+i,13+i,3,3,v->wifi==1?ORANGE:CORAL);
    box(208,14,1,16,FAINT);
    char n[16];
    if(v->battery<0)strcpy(n,"--");
    else snprintf(n,sizeof n,"%d%%",v->battery);
    pixel_text(270-(int)strlen(n)*12,15,n,2,EDGE);
    box(277,14,24,16,STEEL);box(279,16,20,12,INK);box(301,19,3,6,STEEL);
    if(v->battery>=0)box(281,18,(16*v->battery+50)/100,8,v->battery<15?CORAL:MINT);
    if(v->charging)pixel_text(284,15,"+",2,WHITE);
    box(16,43,288,1,FAINT);
    box(16,43,30,2,color);
#ifdef XZ_BT
    if (panel_bt) { draw_bt(v); return; }
    if (menu.page==WAKE_SETUP && call_ui.training) {
        draw_enrollment(wake_page,true);
        return;
    }
#endif
    if (menu.page) { draw_menu(); return; }
    for(int side=0;side<2;side++){
        int sign=side?-1:1;
        for(int y=64;y<183;y+=12)for(int j=0;j<5;j++)box(159+sign*(81+j*12),y,2,2,GRID);
        for(int i=0;i<9;i++){
            int wave=(int)((t/105+3*i)%12); if(wave>6)wave=12-wave;
            int h=(i==3||i==6?4:1);
            if(m==UI_LISTEN||m==UI_REC||m==UI_SPEAK||m==UI_PLAY||m==UI_TONE||m==UI_MIC)
                h+=wave*(v->level>1200?25:4+(int)v->level/60)/6;
            if(m==UI_WAIT||m==UI_JOIN||m==UI_WS)h+=wave*2;
            box(158+sign*(81+i*7),121-h,4,h*2,i==3||h>8?color:STEEL);
        }
    }
    mask_icon(t,color,m==UI_LISTEN||m==UI_REC);
    phrase(160,190,28,WHITE,panel_titles[m]);
    if (m==UI_PLAY || m==UI_TONE || m==UI_LISTEN) {
        char line[48];
        if (m==UI_PLAY) snprintf(line,sizeof line,"CH%u   RMS %u / %u",panel_ch,panel_l,panel_r);
        else if (m==UI_TONE) snprintf(line,sizeof line,"%s",panel_ch==1?"左声道":panel_ch==2?"右声道":"左右同响");
        else snprintf(line,sizeof line,"MIC 1  %u    MIC 2  %u",panel_l,panel_r);
        if (m == UI_LISTEN && panel_retry) {
            phrase(160,222,16,ORANGE,"没收到识别结果，请再说一次");
            phrase(160,244,16,GRAY,"Esc 结束对话");
#ifdef XZ_BT
        } else if (m == UI_LISTEN) {
            phrase(160,222,16,EDGE,line);
            phrase(160,244,16,GRAY,"可以说“进入蓝牙音箱”");
#endif
        } else phrase(160,231,16,EDGE,line);
#ifdef XZ_BT
    } else if (m==UI_READY && panel_monitor) {
        phrase(160,222,16,MINT,"本地唤醒监听中");
        phrase(160,244,16,GRAY,"说出唤醒词，看到聆听再提问");
#endif
    } else if (v->caption && v->caption[0]) subtitles(v->caption,v->page);
    else if (m==UI_SPEAK && panel_prefs.barge==3) phrase(160,231,16,GRAY,"按 Esc 停止播报");
#ifdef XZ_BT
    else if (m==UI_READY && panel_paused)
        phrase(160,231,16,ORANGE,"唤醒暂停  ·  F4 检查设置");
    else if (m==UI_OFF || m==UI_READY)
        phrase(160,231,16,GRAY,m==UI_OFF?"F2 回听  F3 试音  F5 蓝牙":"F5 蓝牙音箱  F9 配网");
#endif
    else phrase(160,231,16,GRAY,panel_hints[m]);
    box(16,268,288,1,FAINT);
    if(m==UI_REC || m==UI_PLAY || m==UI_TONE || m==UI_MIC) keycap(16,"F2","取消");
    else if(m==UI_READY) keycap(16,"F1","对话");
    else if(m==UI_LISTEN) keycap(16,"F1","发送");
    else if(m==UI_SPEAK||m==UI_WAIT) keycap(16,"F1","停止");
    else if(m!=UI_BOOT) keycap(16,"F9","配网");
    if(m==UI_READY || m==UI_OFF || m==UI_WIFI || m==UI_ERROR) keycap(102,"F4","设置");
#ifdef XZ_BT
    if (m==UI_LISTEN || m==UI_WAIT || m==UI_SPEAK) keycap(102,"F5","蓝牙");
#endif
    box(190,282,1,22,FAINT);
    pixel_text(204,286,"V/B",2,GRAY);
    for(int j=0;j<4;j++)box(250+5*j,297-3*j,3,4+3*j,v->volume*4>25*j?color:FAINT);
    snprintf(n,sizeof n,"%02d",v->volume);
    pixel_text(280,286,n,2,WHITE);
}
