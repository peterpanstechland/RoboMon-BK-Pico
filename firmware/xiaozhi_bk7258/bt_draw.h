#pragma once
#include "wake_ui.h"

static void wake_hint(void)
{
    unsigned page=wake_page;
    const char *hint="F6  学习“返回小智”";
    switch (page) {
    case WK_PREP1: hint="本地开麦  ·  请安静准备"; break;
    case WK_SAY1: hint="请说“返回小智”  1/2"; break;
    case WK_PREP2: hint="已听到第一遍  ·  请稍等"; break;
    case WK_SAY2: hint="请说“返回小智”  2/2"; break;
    case WK_SAVED: hint="已保存  ·  即将开始监听"; break;
    case WK_LISTEN: hint="本地监听“返回小智”"; break;
    case WK_RETRY: hint="未学会  ·  F6 重新学习"; break;
    case WK_PAUSE: hint="请先暂停播放，再按 F6"; break;
    case WK_CONFIRM: hint="再按 F7 清除本机口令"; break;
    case WK_ERASED: hint="口令已清除  ·  麦克风已关"; break;
    case WK_FAULT: hint="监听已停  ·  检查双麦和屏幕"; break;
    case WK_STORE_ERROR: hint="存储异常  ·  F7 清除口令"; break;
    case WK_START: hint="正在启动本地监听"; break;
    }
    phrase(160,241,16,page>=WK_PREP1 && page<=WK_LISTEN?MINT:WHITE,hint);
}
/* LCD output only. No radio access or session control from the renderer. */
static void draw_bt(const PanelView *v)
{
    unsigned accent=panel_bt==3?MINT:BLUE;
    box(16,11,288,23,INK);
    box(16,12,26,20,accent);
    pixel_text(18,15,">_",2,INK);
    pixel_text(51,15,"ROBOMON",2,WHITE);
    pixel_text(190,15,"BT / A2DP",2,accent);
    box(16,43,30,2,accent);
    phrase(160,62,16,accent,panel_bt==1?"蓝牙音箱 · 等待配对":
            panel_bt==2?"蓝牙音箱 · 已连接":panel_bt==3?"蓝牙音箱 · 正在播放":"正在退出蓝牙");
    pixel_text(45,102,"ROBOMON AUDIO",3,WHITE);
    char line[48];
    if (panel_bt==1) {
        snprintf(line,sizeof line,"在手机蓝牙中选择  %u s",panel_seconds);
        phrase(160,151,16,EDGE,line);
        box(36,187,248,5,GRID);
        box(36,187,(int)(248*panel_seconds/120),5,BLUE);
        phrase(160,212,16,GRAY,wake_page==WK_LISTEN?"F6 重新学习    F7 清除口令":"连接后请从低音量开始播放");
    } else if (panel_bt==5) {
        phrase(160,167,16,EDGE,"等待喇叭停止后返回小智");
    } else {
        if (panel_hz) snprintf(line,sizeof line,"SBC  %u Hz  /  PCM 16 kHz",panel_hz);
        else snprintf(line,sizeof line,"请在手机开始播放");
        phrase(160,150,16,GRAY,line);
        for (int i=0;i<24;++i)
            box(29+i*11,184,8,10,panel_bt==3 && panel_peak*24>32768u*(unsigned)i?accent:FAINT);
        if (panel_bt==3) snprintf(line,sizeof line,"FRAMES %u   DROP %u",panel_frames,panel_drops);
        else snprintf(line,sizeof line,"已暂停或等待手机音频");
        phrase(160,212,16,EDGE,wake_page==WK_LISTEN && panel_bt==2?"F6 重新学习    F7 清除口令":line);
    }
    if (panel_bt!=5) wake_hint();
    box(16,268,288,1,FAINT);
    left_text(18,284,16,EDGE,"F5 / Esc 返回小智");
    snprintf(line,sizeof line,"V/B  %02d",v->volume);
    pixel_text(220,286,line,2,accent);
}
