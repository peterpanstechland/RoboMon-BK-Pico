/* Screen task owns editing buffers. The renderer sees only the password
 * length. The network task receives one validated copy on Enter. */
#pragma once
#include "prefs.h"

enum { HOME, SETUP, WIFI_MENU, ACCESS_POINTS, NAME_EDIT, KEY_EDIT, CONFIRM_FORGET, PROGRESS,
       WAKE_SETUP, WAKE_DELETE };
#ifdef XZ_BT
#include <stdatomic.h>
/* Only the LCD task edits Menu. The audio worker can read the current
 * page without reading any of the network editor buffers. */
static _Atomic unsigned wake_nav;
#endif
enum { K_ESC=0xb1, K_LEFT=0xb4, K_UP=0xb5, K_DOWN=0xb6, K_RIGHT=0xb7,
       F1_KEY=0x81, F2_KEY, F3_KEY, F4_KEY, F5_KEY, F6_KEY, F7_KEY, F8_KEY, F9_KEY };
typedef struct {
    unsigned page, row, revision, typed;
    bool secure;
    char name[33];
    const char *notice;
} Menu;
enum { NOOP, ADJUST, SCAN, PHONE, REJOIN, FORGET, JOIN, LEAVE,
       CALL_LEARN, CALL_SWITCH, CALL_ERASE, CALL_CANCEL };
static inline void switch_page(Menu *m, unsigned page)
{
    m->page = page;
#ifdef XZ_BT
    wake_nav = page;
#endif
    m->row = 0;
    m->notice = NULL;
    ++m->revision;
}

static inline unsigned menu_key(Menu *m, const NetworkView *net, char *password, unsigned key)
{
    bool enter = key == 10 || key == 13;
    ++m->revision;
    m->notice = NULL;
#ifdef XZ_BT
    if (m->page==WAKE_SETUP || m->page==WAKE_DELETE) {
        if (key==K_ESC || key==F4_KEY) {
            if (m->page==WAKE_DELETE) {
                switch_page(m,WAKE_SETUP);
                m->row=2;
            } else {
                switch_page(m,SETUP);
                m->row=XZ_WAKE;
            }
            return CALL_CANCEL;
        }
        if (m->page==WAKE_DELETE) {
            if (!enter) return NOOP;
            switch_page(m,WAKE_SETUP);
            return CALL_ERASE;
        }
        if (key==K_UP) m->row=(m->row+2)%3;
        if (key==K_DOWN) m->row=(m->row+1)%3;
        if (!enter) return NOOP;
        if (!m->row) return CALL_LEARN;
        if (m->row==1) return CALL_SWITCH;
        switch_page(m,WAKE_DELETE);
        return NOOP;
    }
#endif
    if (key == K_ESC || (m->page == SETUP && key == F4_KEY)) {
        unsigned old = m->page;
        scrub(password, 64);
        m->typed = 0;
        switch_page(m, old == SETUP || old == WIFI_MENU || old == PROGRESS ? HOME : WIFI_MENU);
        return old == PROGRESS && net->state != NW_UP ? LEAVE : NOOP;
    }
    if (m->page == SETUP) {
        if (key == K_UP) m->row = (m->row+XZ_ROWS-1)%XZ_ROWS;
        if (key == K_DOWN || key == F3_KEY) m->row = (m->row+1)%XZ_ROWS;
#ifdef XZ_BT
        if (m->row==XZ_WAKE) {
            if (enter || key==K_RIGHT) switch_page(m,WAKE_SETUP);
            return NOOP;
        }
#endif
        if (m->row == XZ_NET && (enter || key == K_RIGHT)) switch_page(m,WIFI_MENU);
        else if (m->row != XZ_NET && (key == K_LEFT || key == K_RIGHT ||
                 key == 'v' || key == 'b' || key == 'V' || key == 'B')) return ADJUST;
    } else if (m->page == WIFI_MENU) {
        if (key == K_UP) m->row = (m->row+4)%5;
        if (key == K_DOWN) m->row = (m->row+1)%5;
        if (!enter) return NOOP;
        if (!m->row) return SCAN;
        if (m->row == 1) {
            m->name[0] = 0;
            m->secure = false;
            switch_page(m,NAME_EDIT);
        }
        if (m->row == 2) return PHONE;
        if (m->row == 3 && net->saved) return REJOIN;
        if (m->row == 4 && net->saved) switch_page(m,CONFIRM_FORGET);
    } else if (m->page == ACCESS_POINTS) {
        if (key == F5_KEY) return SCAN;
        if (!net->count || m->row >= net->count) return NOOP;
        if (key == K_UP) m->row = (m->row+net->count-1)%net->count;
        if (key == K_DOWN) m->row = (m->row+1)%net->count;
        if (enter) {
            const Network *ap = net->list+m->row;
            strcpy(m->name,ap->name);
            m->secure = ap->auth;
            scrub(password,64);
            m->typed = 0;
            switch_page(m,KEY_EDIT);
        }
    } else if (m->page == NAME_EDIT) {
        if (enter && m->name[0]) {
            scrub(password,64);
            m->typed = 0;
            switch_page(m,KEY_EDIT);
        } else if (!edit_char(m->name,sizeof m->name,key)) m->notice = "请输入 1 到 32 字节的名称";
    } else if (m->page == KEY_EDIT) {
        if (enter) {
            if ((!m->secure || password[0]) && valid_wifi(m->name,password,"")) return JOIN;
            m->notice = "密码需 8 到 63 字节";
        } else {
            if (!edit_char(password,64,key) && key != 8) m->notice = "只支持可打印英文字符";
            m->typed = strlen(password);
        }
    } else if (m->page == CONFIRM_FORGET && enter) return FORGET;
    else if (m->page == PROGRESS && enter &&
             net->state != NW_JOIN && net->state != NW_SCAN && net->state != NW_PHONE &&
             net->state != NW_RETRY) switch_page(m,net->state==NW_UP ? HOME : WIFI_MENU);
    return NOOP;
}
