#pragma once
#include "wake_ui.h"

static const char *wake_feedback(unsigned note)
{
    switch (note) {
    case WH_SHORT: return "声音太短，请完整说四个字";
    case WH_LONG: return "声音过长，说完请停顿";
    case WH_WEAK: return "声音太轻，请靠近一点";
    case WH_SPEED: return "两遍时长不同，请平稳地说";
    case WH_DIFFERENT: return "两遍发音不同，请再说一遍";
    case WH_TIMEOUT: return "没有听到口令";
    default: return "请安静准备";
    }
}

static void draw_enrollment(unsigned page, bool standby)
{
    unsigned note=wake_note;
    bool say=page==WK_SAY1 || page==WK_SAY2;
    bool second=page==WK_PREP2 || page==WK_SAY2;
    unsigned ink=say?MINT:note?ORANGE:BLUE;
    phrase(160,58,16,EDGE,standby?"本地开麦  ·  学习唤醒词":"本地开麦  ·  学习口令");
    pixel_text(127,90,second?"2/2":"1/2",4,ink);
    if (say) phrase(160,139,16,WHITE,standby?
                    (second?"再说一遍相同的唤醒词":"现在请说自定义唤醒词"):"现在请说“返回小智”");
    else if (note) phrase(160,139,16,ink,wake_feedback(note));
    else phrase(160,139,16,EDGE,second?"已收到第一遍，准备第二遍":"请稍等，看到提示再说");
    unsigned level=wake_meter;
    for (unsigned i=0;i<24;i++)
        box(29+i*11,181,8,12,level>24+i*i*4?ink:FAINT);
    const char *next=second?"只需再说第二遍":"只需再说第一遍";
    phrase(160,220,16,GRAY,say?"自然说一遍，说完停一下":note?next:standby?"建议四个字，如“小智小智”":"无需再按 F6");
    box(16,268,288,1,FAINT);
    left_text(18,284,16,EDGE,standby?"Esc 取消学习":"F5 / Esc 退出学习并返回");
}

static void wake_hint(unsigned page)
{
    const char *hint="F6  学习“返回小智”";
    switch (page) {
    case WK_PREP1: hint="本地开麦  ·  请安静准备"; break;
    case WK_SAY1: hint="请说“返回小智”  1/2"; break;
    case WK_PREP2: hint="已听到第一遍  ·  请稍等"; break;
    case WK_SAY2: hint="请说“返回小智”  2/2"; break;
    case WK_SAVED: hint="已保存  ·  即将开始监听"; break;
    case WK_LISTEN: hint="本地监听“返回小智”"; break;
    case WK_RETRY: hint=wake_feedback(wake_note); break;
    case WK_PAUSE: hint="请先暂停播放，再按 F6"; break;
    case WK_CONFIRM: hint="再按 F7 清除本机口令"; break;
    case WK_ERASED: hint="口令已清除  ·  麦克风已关"; break;
    case WK_FAULT: hint="监听已停  ·  检查双麦和屏幕"; break;
    case WK_STORE_ERROR: hint="存储异常  ·  F7 清除口令"; break;
    case WK_START: hint="正在启动本地监听"; break;
    }
    phrase(160,243,16,page>=WK_PREP1 && page<=WK_LISTEN?MINT:GRAY,hint);
}

/* Two-pixel turntable artwork, sharing the avatar's cell grid and palette. */
static void bt_mark(int x,int y,int s,unsigned ink)
{
    box(x-s,y-9*s,2*s,18*s,ink);
    for (int j=0;j<=5;j++) {
        int a=x+(j-1)*s;
        box(a,y+(-9+j)*s,2*s,2*s,ink);
        box(a,y+(7-j)*s,2*s,2*s,ink);
        box(a,y+(-1-j)*s,2*s,2*s,ink);
        box(a,y+(-1+j)*s,2*s,2*s,ink);
        box(x-(j+1)*s,y+(-1-j)*s,2*s,2*s,ink);
        box(x-(j+1)*s,y+(-1+j)*s,2*s,2*s,ink);
    }
}

static bool bt_learning(unsigned page)
{
    return page>=WK_PREP1 && page<=WK_SAY2;
}

static void record_skull(unsigned paper)
{
    /* Keep the label legible as the grooves rotate around it. */
    slope(24,6,10,11,-1,0,NIGHT);
    slope(30,4,8,11,-1,-1,NIGHT);
    slope(25,5,0,5,0,1,NIGHT);
    twin(0,30,9,9,NIGHT);
    slope(39,4,0,10,0,-1,NIGHT);
    twin(0,43,6,2,NIGHT);
    twin(1,45,3,2,NIGHT);
    twin(4,45,6,1,NIGHT);
    cell(-4,27,2,1,paper);
    cell(-3,28,2,1,paper);
    cell(-2,29,2,1,paper);
    cell(-3,30,2,1,paper);
    cell(-4,31,2,1,paper);
    cell(0,31,4,1,paper);
    slope(34,3,5,7,-2,0,SHELL);
    twin(2,37,6,1,SHELL);
    twin(3,38,5,1,SHELL);
    twin(0,39,1,2,paper);
    twin(1,40,2,1,paper);
    twin(0,43,1,4,paper);
    twin(3,43,4,3,paper);
}

static void vinyl(unsigned phase,unsigned accent)
{
    enum { WAX=RGB16(26,24,55), TRACK=RGB16(54,47,101),
           EDGE_LIT=RGB16(114,97,195), GLOW=RGB16(158,128,252) };
    static const int8_t wave[24]={0,17,32,45,55,62,64,62,55,45,32,17,
                                   0,-17,-32,-45,-55,-62,-64,-62,-55,-45,-32,-17};
    int a=wave[phase%24],b=-wave[(phase+6)%24];
    for (int j=-35;j<=35;j++) for (int i=-35;i<=35;i++) {
        int rr=i*i+j*j;
        if (rr>=35*35) continue;
        unsigned c;
        if (rr>=34*34) c=j<0?GLOW:EDGE_LIT;
        else if (rr>33*33) c=NIGHT;
        else if (rr>17*17) {
            int groove=rr>31*31 || (rr<29*29 && rr>28*28) ||
                       (rr<26*26 && rr>25*25) || (rr<22*22 && rr>21*21);
            int line=2*i-3*j;
            if (line<0) line=-line;
            int shine=line<14 || (line>21 && line<27);
            c=shine?(groove?GLOW:EDGE_LIT):(groove?TRACK:WAX);
            if (rr<19*19) c=NIGHT;
            int dot=a*i+b*j,cross=b*i-a*j;
            if (dot>0 && rr>=29*29 && rr<=31*31 && cross>=-375 && cross<=204)
                c=cross< -100?accent:SHELL;
            if (dot<0 && rr>=29*29 && rr<=31*31 && cross>=-212 && cross<=212)
                c=GLOW;
            if (dot<0 && rr>=22*22 && rr<=24*24 && cross>=-145 && cross<=138)
                c=accent;
        } else {
            c=rr>=16*16?shade(accent,19):accent;
            if (rr<16*16 && j<-13) c=SHELL;
        }
        cell(i,j+35,1,1,c);
    }
    if (panel_bt==1) bt_mark(161,110,2,NIGHT);
    else if (panel_bt==5) cut_box(149,98,24,24,3,NIGHT);
    else record_skull(accent);
}

static void stylus(bool lowered)
{
    /* Pivot and polished cue arm. Leave the side meters clear. */
    int d=lowered?31:12;
    for (int pass=0;pass<3;pass++) {
        int w=pass==0?11:pass==1?7:3;
        int x=238-(pass==2?2:0);
        unsigned c=pass==0?NIGHT:pass==1?SHADOW:SHELL;
        box(x-w/2,53,w,42,c);
        for(int k=0;k<d;k++) box(x-w/2-k,94+k-w/2,w,w,c);
    }
    cut_box(224,42,29,29,7,NIGHT);
    cut_box(227,45,23,23,6,SHADOW);
    cut_box(230,48,17,17,4,IRON);
    cut_box(233,51,11,11,3,SHELL);
    box(237,54,3,5,NIGHT);
    int x=238-d,y=94+d;
    for(int i=0;i<12;i++) box(x-i-6,y+i-5,13,12,NIGHT);
    for(int i=0;i<12;i++) box(x-i-4,y+i-3,9,8,i<7?SHELL:PINK);
    box(x-14,y+15,4,3,WHITE);
}

static void deck_meters(unsigned tick,unsigned accent,bool active)
{
    static const uint16_t palette[15]={
        0x371f,0x371f,0x469f,0x459f,0x447f,0x6bff,0x937f,0xb39f,
        0xcb3d,0xeb3a,0xfb17,0xfb33,0xfc0d,0xfd6a,0xfe68
    };
    for (int i=0;i<8;i++) {
        unsigned level=active?(panel_bands>>(i*4))&15:0;
        int l=39+i*4;
        if (panel_bt==1) {
            unsigned wave=(tick/165+12-i)%12;
            level=wave<5?2*(5-wave):0;
        }
        twin(l,51,l+3,1,IRON);
        if (!active && (panel_bt==2 || panel_bt==3) && (i==2 || i==5))
            twin(l,48,l+3,4,accent);
        for(unsigned k=0;k<level;k++)
            twin(l,51-2*(int)k,l+3,1,panel_bt==1?shade(accent,32-k):palette[k]);
        if(level) twin(l,50-2*(int)level,l+3,1,level>11?SHELL:accent);
    }
    star(-55,10,3,accent);
    star(-66,16,1,SHADOW);
    star(-46,58,1,SHELL);
    star(53,59,2,LILAC);
    star(63,15,1,SHELL);
    cell(68,54,1,1,SHADOW);
    cell(-44,18,1,1,IRON);
    cell(-65,60,1,1,STEEL);
    cell(45,64,1,1,IRON);
}

static void deck_title(unsigned accent)
{
    pixel_text(45,187,"ROBOMON",3,WHITE);
    pixel_text(189,187,"AUDIO",3,accent);
}

static void deck_status(unsigned accent,bool active)
{
    char line[48];
    if (panel_bt==1) {
        snprintf(line,sizeof line,"蓝牙配对中   %u:%02u",panel_seconds/60,panel_seconds%60);
        phrase(160,218,16,accent,line);
    } else if (panel_bt==5) {
        phrase(160,218,16,EDGE,"正在返回小智");
    } else if (active) {
        int start=panel_hz%1000?58:67;
        for(int i=0;i<7;i++) box(start+2*i,219+i,2,14-2*i,accent);
        if(panel_hz%1000)
            snprintf(line,sizeof line,"正在播放  ·  %u.%u kHz",panel_hz/1000,panel_hz/100%10);
        else snprintf(line,sizeof line,"正在播放  ·  %u kHz",panel_hz/1000);
        phrase(171,218,16,EDGE,line);
    } else {
        phrase(160,218,16,accent,"已连接  ·  等待手机播放");
    }
}

static void deck_stats(unsigned accent,unsigned page)
{
    char data[48];
    pixel_text(72,50,"A2DP / SBC",3,accent);
    static const char *const labels[]={"输入采样率","扬声器输出","解码帧数","丢弃计数","音频峰值"};
    for (int i=0;i<5;i++) {
        int y=88+25*i;
        left_text(24,y,16,GRAY,labels[i]);
        if (i==0 && !panel_hz) strcpy(data,"--");
        else if (i==0) snprintf(data,sizeof data,"%u HZ",panel_hz);
        else if (i==1) strcpy(data,"16000 HZ");
        else snprintf(data,sizeof data,"%u",i==2?panel_frames:i==3?panel_drops:panel_peak);
        pixel_text(296-(int)strlen(data)*12,y+1,data,2,i==3 && panel_drops?ORANGE:WHITE);
    }
    if (page==WK_LISTEN)
        phrase(160,218,16,accent,"F6 重新学习    F7 清除口令");
    else deck_status(accent,panel_bt==3 && panel_moving);
}

/* LCD output only. No radio access or session control from the renderer. */
static void draw_bt(const PanelView *v)
{
    unsigned page=wake_page;
    bool active=panel_bt==3 && panel_moving;
    unsigned accent=panel_bt==1?ICE:panel_bt==5?LIP:active?GOLD:LILAC;
    topbar(v,accent);
    if (panel_bt!=5 && bt_learning(page)) {
        draw_enrollment(page,false);
        return;
    }
    if (bt_detail && panel_bt!=5) deck_stats(accent,page);
    else {
        deck_meters(v->elapsed,accent,active);
        vinyl(active?v->elapsed/105:0,accent);
        stylus(active);
        deck_title(accent);
        deck_status(accent,active);
    }
    if (page==WK_RETRY && panel_bt!=5) {
        box(8,216,304,21,INK);
        phrase(160,218,16,GRAY,"已停止学习  ·  按 F6 重试");
    }
    if (panel_bt!=5) wake_hint(page);
    footer();
    if (panel_bt!=5) {
        keycap(14,"F5","返回",accent);
        keycap(105,"F8",bt_detail?"唱机":"详情",FAINT);
    }
    volume_bar(v,accent);
}
