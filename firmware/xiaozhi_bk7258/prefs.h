#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

enum { XZ_VOL, XZ_PROFILE, XZ_GATE, XZ_FOLLOW, XZ_LCD, XZ_KEYS,
#ifdef XZ_BT
       XZ_WAKE,
#endif
       XZ_NET, XZ_ROWS };
typedef struct {
    uint8_t version, volume, profile, barge, follow, lcd, keys;
} Preferences;
#define XZ_DEFAULTS ((Preferences){2, 12, 2, 1, 1, 160, 0})
static inline bool valid_prefs(Preferences p)
{
    return p.version == 2 && p.volume <= 25 && p.profile >= 1 && p.profile <= 3 &&
           p.barge <= 3 && p.follow <= 1 && p.lcd >= 16 && p.lcd <= 240 && p.keys <= 240;
}

static inline unsigned step_setting(unsigned row, unsigned value, int direction)
{
    static const uint8_t lo[] = {0,1,0,0,16,0}, hi[] = {25,3,3,1,240,240};
    if (row > XZ_KEYS) return value;
    int n = (int)value + direction * (row >= XZ_LCD ? 16 : 1);
    return n < lo[row] ? lo[row] : n > hi[row] ? hi[row] : (unsigned)n;
}

typedef struct { char ssid[33], key[64], url[180]; } WifiProfile;
static inline bool valid_field(const char *s, size_t max)
{
    if (!s || strlen(s) > max) return false;
    for (; *s; ++s)
        if ((uint8_t)*s < 32 || *s == 127) return false;
    return true;
}

static inline bool valid_wifi(const char *ssid, const char *key, const char *url)
{
    return valid_field(ssid,32) && ssid[0] && valid_field(key,63) &&
           (!key[0] || strlen(key) >= 8) && valid_field(url,179) &&
           (!url[0] || (!strncmp(url,"https://",8) && url[8] && url[8] != '/' &&
                        !strpbrk(url, " \t@#")));
}

enum { NW_IDLE, NW_SCAN, NW_LIST, NW_JOIN, NW_UP, NW_FAIL, NW_PHONE,
       NW_RETRY, NW_SAVED, NW_ERASED, NW_EXPIRED, NW_STORE_ERR };
typedef struct { char name[33]; int rssi; int auth; } Network;
typedef struct {
    unsigned generation, state, count, attempt, seconds;
    bool saved;
    unsigned wifi_mode;
    char ssid[33], ip[16], ap[24], secret[13];
    Network list[24];
} NetworkView;
static inline int expired(uint32_t now, uint32_t deadline)
{
    return (int32_t)(now - deadline) >= 0;
}

static inline void scrub(void *ptr, unsigned size)
{
    volatile unsigned char *p = ptr;
    while (size--) *p++ = 0;
}

static inline bool edit_char(char *field, unsigned cap, unsigned key)
{
    unsigned n = strlen(field);
    if (key == 8 || key == 127) {
        if (!n) return false;
        field[n-1] = 0;
    } else {
        if (key < 32 || key >= 127 || n + 1 >= cap) return false;
        field[n] = (char)key;
        field[n+1] = 0;
    }
    return true;
}
