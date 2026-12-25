/* The 320 x 320 layout reserves 44 px for status and 48 px for shortcuts. */
#pragma once
static void clipped_label(int x, int y, int width, unsigned color, const char *text)
{
    const char *p=text;
    int w=0;
    while (*p) {
        const char *next=p;
        int span=cell_width(next_rune(&next),16);
        if (w+span>width) break;
        w+=span;
        p=next;
    }
    caption(x+w/2,y,16,color,text,p);
}
static void right_label(int x, int y, unsigned color, const char *s)
{
    const char *q=s;
    int width=0;
    while (*q) width+=cell_width(next_rune(&q),16);
    left_text(x-width,y,16,color,s);
}
static void menu_row(int y, int selected, const char *name, const char *val, int dim)
{
    if (selected) {
        box(16,y,288,25,FAINT);
        box(16,y,3,25,MINT);
    }
    clipped_label(27,y+4,val?176:262,dim?STEEL:selected?WHITE:EDGE,name);
    if (val) right_label(293,y+4,selected?MINT:GRAY,val);
}
static void menu_footer(const char *a,const char *b)
{
    box(16,270,288,1,FAINT);
    left_text(18,284,16,MINT,a);
    right_label(302,284,GRAY,b);
}
#ifdef XZ_BT
static void draw_call_menu(void)
{
    bool saved=call_ui.saved, enabled=call_ui.enabled;
    left_text(18,53,16,MINT,"学习唤醒词");
    right_label(302,53,STEEL,"LOCAL / MIC");
    if (menu.page==WAKE_DELETE) {
        phrase(160,116,16,WHITE,"删除待机唤醒词？");
        phrase(160,149,16,GRAY,"不会删除音箱的返回口令");
        menu_footer("Enter 确认删除","Esc 取消");
        return;
    }
    menu_row(82,menu.row==0,saved?"重新学习":"开始学习","Enter",0);
    menu_row(112,menu.row==1,"待机唤醒",!saved?"未录入":enabled?"开启":"关闭",!saved);
    menu_row(142,menu.row==2,"删除唤醒词",NULL,!saved);
    const char *line="说两遍自选口令，建议四个字";
    unsigned color=MINT;
    switch ((unsigned)call_ui.notice) {
    case CN_SAVED: line="已学会，返回主页即可使用"; break;
    case CN_ON: line="待机唤醒已开启"; break;
    case CN_OFF: line="已关闭，保留唤醒词"; break;
    case CN_ERASED: line="已删除待机唤醒词"; break;
    case CN_EMPTY: line="请先学习唤醒词"; break;
    case CN_STORAGE: line="保存失败，请重试"; color=ORANGE; break;
    case CN_CAPTURE: line="麦克风暂停，请重新学习"; color=ORANGE; break;
    case CN_RETRY: line=wake_feedback(call_ui.reason); color=ORANGE; break;
    case CN_CANCEL: line="已取消，原设置不变"; break;
    case CN_BUSY: line="请等设备空闲后再试"; color=ORANGE; break;
    default: break;
    }
    phrase(160,184,16,color,line);
    phrase(160,214,16,GRAY,"学好后在就绪主页本地监听");
    phrase(160,237,16,GRAY,"唤醒后，提问语音发给小智");
    menu_footer("Enter 确定","Esc 返回");
}
#endif

static void draw_menu(void)
{
#ifdef XZ_BT
    if (menu.page==WAKE_SETUP || menu.page==WAKE_DELETE) {
        draw_call_menu();
        return;
    }
#endif
    const NetworkView *net=panel_net;
    const Preferences s=panel_prefs;
    char val[48];
    const char *tag="Wi-Fi 6 / 2.4G";
    const char *title="无线网络";
    if (menu.page==SETUP) {title="设备设置";tag="PICO / XZ 2";}
    if (menu.page==ACCESS_POINTS) title="选择网络";
    if (menu.page==KEY_EDIT) title="输入密码";
    if (menu.page==NAME_EDIT) title="隐藏网络";
    if (menu.page==CONFIRM_FORGET) title="忘记网络";
    if (menu.page==PROGRESS && net->state==NW_PHONE) title="手机配网";
    left_text(18,53,16,MINT,title);
    right_label(302,53,STEEL,tag);
    if (menu.page==SETUP) {
        static const char *const names[]={"扬声器音量","双麦回听增强","语音打断","连续对话","屏幕背光","键盘背光",
#ifdef XZ_BT
            "学习唤醒词",
#endif
            "无线网络"};
        static const char *const modes[]={"灵敏","标准","严格","关闭"};
        for (unsigned i=0;i<XZ_ROWS;i++) {
            const char *value=val;
            switch (i) {
            case XZ_VOL: snprintf(val,sizeof val,"%02u / 25",s.volume);break;
            case XZ_PROFILE: snprintf(val,sizeof val,"%u / 3",s.profile);break;
            case XZ_GATE: value=modes[s.barge];break;
            case XZ_FOLLOW: value=s.follow?"开启":"关闭";break;
            case XZ_LCD: snprintf(val,sizeof val,"%u",s.lcd);break;
            case XZ_KEYS: snprintf(val,sizeof val,"%u",s.keys);break;
#ifdef XZ_BT
            case XZ_WAKE: value=!call_ui.saved?"录入 >":call_ui.enabled?"开启 >":"关闭 >";break;
#endif
            default: value=net->state==NW_UP?panel_link:"设置 >";break;
            }
            menu_row((XZ_ROWS==8?69+25*i:78+26*i),i==menu.row,names[i],value,0);
        }
        menu_footer(menu.notice?menu.notice:panel_flash?"保存失败":menu.row>XZ_KEYS?"Enter 打开":"上下选择  左右调节","F4 返回");
    } else if (menu.page==WIFI_MENU) {
        static const char *const names[]={"扫描附近网络","手动输入名称","用手机配网","连接已存网络","忘记已存网络"};
        clipped_label(19,81,280,net->state==NW_UP?LIME:GRAY,net->saved?net->ssid:"尚未保存网络");
        for (unsigned i=0;i<5;i++) menu_row(106+i*27,menu.row==i,names[i],NULL,i>=3&&!net->saved);
        left_text(20,246,16,STEEL,net->state==NW_UP?"重新配网会断开当前连接":"连接成功后保存并自动重连");
        menu_footer("上下选择  Enter 确定","Esc 返回");
    } else if (menu.page==ACCESS_POINTS) {
        if (!net->count) phrase(160,151,16,GRAY,"未发现网络，返回可手动输入");
        unsigned first=menu.row/6*6;
        for (unsigned i=first;i<net->count && i<first+6;i++) {
            const Network *ap=net->list+i;
            snprintf(val,sizeof val,"%s %d",ap->auth?"加密":"开放",ap->rssi);
            menu_row(80+27*(i-first),menu.row==i,ap->name,val,0);
        }
        if (net->count) {
            snprintf(val,sizeof val,"%02u / %02u",menu.row+1,net->count);
            right_label(298,246,STEEL,val);
        }
        menu_footer("Enter 选择  F5 刷新","Esc 返回");
    } else if (menu.page==KEY_EDIT || menu.page==NAME_EDIT) {
        int pw=menu.page==KEY_EDIT;
        clipped_label(22,96,275,GRAY,pw?menu.name:"SSID");
        box(18,125,284,46,GRID);
        box(18,170,284,2,MINT);
        if (pw) {
            unsigned n=menu.typed>24?24:menu.typed;
            for (unsigned i=0;i<n;i++) box(32+i*10,145,5,5,MINT);
            box(31+n*10,139,1,16,WHITE);
        } else {
            const char *s=menu.name;
            if (strlen(s)>27) s+=strlen(s)-27;
            left_text(28,139,16,WHITE,s);
        }
        snprintf(val,sizeof val,"%u / %u",pw?menu.typed:(unsigned)strlen(menu.name),pw?63:32);
        right_label(296,182,GRAY,val);
        left_text(22,211,16,menu.notice?CORAL:EDGE,menu.notice?menu.notice:
                  pw?(menu.secure?"输入密码后按 Enter":"开放网络可留空"):"中文名称请使用手机配网");
        menu_footer(pw?"Enter 连接":"Enter 下一步","Esc 取消");
    } else if (menu.page==CONFIRM_FORGET) {
        phrase(160,106,16,WHITE,"删除已保存的网络和密码？");
        clipped_label(28,149,260,ORANGE,net->ssid);
        phrase(160,202,16,GRAY,"设备身份与音量设置会保留");
        menu_footer("Enter 确认删除","Esc 取消");
    } else if (net->state==NW_PHONE) {
        left_text(20,85,16,GRAY,"1  连接临时热点");
        left_text(36,108,16,WHITE,net->ap);
        left_text(20,137,16,GRAY,"2  热点没有密码");
        left_text(36,160,16,MINT,"连上后保持这个热点");
        left_text(20,189,16,GRAY,"3  用手机浏览器打开");
        left_text(36,212,16,WHITE,"http://192.168.4.1");
        snprintf(val,sizeof val,"剩余 %u 秒",net->seconds);
        menu_footer(val,"Esc 关闭");
    } else {
        const char *text="正在准备",*hint="请稍候";
        switch(net->state) {
        case NW_SCAN: text="正在扫描附近网络";break;
        case NW_JOIN: text="正在连接网络";hint="等待分配 IP 地址";break;
        case NW_RETRY: text="信号中断";hint="稍后自动重试";break;
        case NW_FAIL: text="连接失败";hint="检查密码、信号和 2.4 GHz";break;
        case NW_STORE_ERR: text="无法保存设置";hint="请检查存储后重试";break;
        case NW_UP: text="已连接无线网络";hint=net->ip;break;
        case NW_ERASED: text="已忘记网络";hint="现在可以重新配网";break;
        case NW_EXPIRED: text="配网热点已关闭";hint="需要时重新开启";break;
        }
        phrase(160,122,16,WHITE,text);
        phrase(160,159,16,net->state==NW_FAIL?CORAL:MINT,hint);
        if (net->state==NW_UP) {
            clipped_label(26,201,264,GRAY,net->ssid);
            if (net->wifi_mode==2) phrase(160,231,16,BLUE,"SDK 报告支持 HE / 11ax");
        }
        menu_footer(net->state==NW_JOIN||net->state==NW_RETRY||net->state==NW_SCAN?"请稍候":"Enter 继续","Esc 返回");
    }
}
