#include "menu.h"
#include "gate.h"
#include "speech_level.h"
#include "pc_pwm_duty.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    Preferences p=XZ_DEFAULTS;
    assert(valid_prefs(p));
    p.lcd=0;
    assert(!valid_prefs(p));
    assert(step_setting(XZ_LCD,16,-1)==16 && step_setting(XZ_KEYS,0,-1)==0);
    assert(step_setting(XZ_VOL,25,1)==25 && step_setting(XZ_PROFILE,3,1)==3);
    assert(expired(0x8u,0xfffffff0u) && !expired(0xfffffff0u,0x8u));
    NetworkView net={.saved=true,.count=2,.list={{"Alpha",-40,1},{"Bravo",-63,0}}};
    Menu m={.page=SETUP};
    char secret[64]={0};
    assert(menu_key(&m,&net,secret,K_RIGHT)==ADJUST);
    menu_key(&m,&net,secret,K_UP);
    assert(m.row==XZ_NET);
#ifdef XZ_BT
    menu_key(&m,&net,secret,K_UP);
    assert(m.row==XZ_WAKE && menu_key(&m,&net,secret,13)==NOOP && m.page==WAKE_SETUP);
    assert(menu_key(&m,&net,secret,13)==CALL_LEARN);
    menu_key(&m,&net,secret,K_DOWN);
    assert(menu_key(&m,&net,secret,13)==CALL_SWITCH);
    menu_key(&m,&net,secret,K_DOWN);
    assert(menu_key(&m,&net,secret,13)==NOOP && m.page==WAKE_DELETE);
    assert(menu_key(&m,&net,secret,K_ESC)==CALL_CANCEL && m.page==WAKE_SETUP);
    menu_key(&m,&net,secret,13);
    assert(menu_key(&m,&net,secret,13)==CALL_ERASE && m.page==WAKE_SETUP);
    assert(menu_key(&m,&net,secret,K_ESC)==CALL_CANCEL && m.row==XZ_WAKE);
    menu_key(&m,&net,secret,K_DOWN);
    assert(m.row==XZ_NET && wake_nav==SETUP);
    puts("PASS F4 standby menu, toggle, confirm and cancel");
#endif
    menu_key(&m,&net,secret,13);
    assert(m.page==WIFI_MENU && menu_key(&m,&net,secret,10)==SCAN);
    m.row=2;
    assert(menu_key(&m,&net,secret,10)==PHONE);
    m.row=4;
    assert(menu_key(&m,&net,secret,13)==NOOP && m.page==CONFIRM_FORGET);
    assert(menu_key(&m,&net,secret,13)==FORGET);
    switch_page(&m,ACCESS_POINTS);
    menu_key(&m,&net,secret,10);
    assert(m.page==KEY_EDIT && !strcmp(m.name,"Alpha") && m.secure);
    assert(menu_key(&m,&net,secret,13)==NOOP);
    for (int j=0;j<8;j++) menu_key(&m,&net,secret,'b');
    assert(m.typed==8 && menu_key(&m,&net,secret,13)==JOIN);
    menu_key(&m,&net,secret,8);
    assert(menu_key(&m,&net,secret,10)==NOOP);
    menu_key(&m,&net,secret,K_ESC);
    for (unsigned i=0;i<64;i++) assert(secret[i]==0);
    switch_page(&m,ACCESS_POINTS);
    menu_key(&m,&net,secret,K_DOWN);
    menu_key(&m,&net,secret,13);
    assert(!m.secure && menu_key(&m,&net,secret,13)==JOIN);
    assert(!valid_wifi("", "", "") && !valid_wifi("Open","","http://example.org"));
    assert(!valid_wifi("Test","1234567","") && valid_wifi("Test","","https://example.org/"));
    assert(!valid_wifi("Test","12345678","https://example.org\r\n"));
    assert(!valid_wifi("abcdefghijklmnopqrstuvwxyzABCDEFG", "", ""));
    SpeechLevel level={24,256};
    int16_t frame[320]={0};
    assert(normalize_speech(&level,frame,320,0)==0);
    for (unsigned i=0;i<320;++i) frame[i]=120;
    assert(normalize_speech(&level,frame,320,120)>180);
    for (unsigned i=0;i<320;++i) frame[i]=-32768;
    assert(normalize_speech(&level,frame,320,32768)<=30720);
    Gate gate={0};
    for (int mode=1;mode<=2;mode++) {
        barge_set(mode);
        gate=(Gate){0};
        for (int i=0;i<100;i++) assert(!interrupt_reply(&gate,1,2000,180,25,4800,0));
        unsigned frames=mode==1?14:24;
        for (unsigned i=1;i<frames;i++) assert(!interrupt_reply(&gate,1,2000,180,25,0,0));
        assert(interrupt_reply(&gate,1,2000,180,25,0,0));
    }
    gate=(Gate){0};
    barge_set(0);
    for (int i=0;i<5;i++) assert(!interrupt_reply(&gate,1,900,180,25,8000,0));
    assert(interrupt_reply(&gate,1,900,180,25,8000,0));
    barge_set(3);
    assert(!interrupt_reply(&gate,1,3000,180,25,0,0));
    puts("PASS loud echo, pause barge-in, sensitive and off");
    for (unsigned j=0;j<256;j++) assert(!interrupt_voice(&gate,1,3000,180));
    for (int x=-32768;x<32768;x++){
        assert(pc_live_compare(x,0)==SPK_CENTER);
        int16_t sample=x;
        assert(pc_live_compare(x,25)==pc_compare(&sample,1,SPK_RAMP,4));
    }
    puts("PASS controls, input, Wi-Fi fields, timers, barge off, 65536 PWM values");
}
