#pragma once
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
        phrase(160,219,16,GRAY,"连接后请从低音量开始播放");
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
        phrase(160,218,16,EDGE,line);
    }
    box(16,268,288,1,FAINT);
    left_text(18,284,16,EDGE,"F5 / Esc 返回小智");
    snprintf(line,sizeof line,"V/B  %02d",v->volume);
    pixel_text(220,286,line,2,accent);
}
