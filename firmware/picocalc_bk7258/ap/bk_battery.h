/* RoboMon BK Pico A9.5 EVT R1 | CW2015CHBD and BQ25185, same wiring as A9.4
 * GPIO numbers are BK7258 Pxx, not Pico header labels or module pad numbers.
 * Provide 7-bit address bus callbacks. Success = 0. A read writes the register
 * address followed by a repeated START and a burst, high byte first.
 * Do not infer physical pack presence from the charger or SOC registers.
 */
#ifndef ROBOMON_A91_FG_H
#define ROBOMON_A91_FG_H
#include <stdint.h>
enum { BK_FG_SDA=12, BK_FG_SCL=13, BK_FG_ALRT_N=30,
       BK_STAT1=18, BK_STAT2=19, BK_FG_ADDR7=0x62 };
typedef struct {
    int (*read)(uint8_t address, uint8_t reg, uint8_t *data, uint8_t count);
    int (*write_byte)(uint8_t address, uint8_t reg, uint8_t value);
} bk_fg_bus;
typedef struct {
    uint16_t millivolts;
    uint16_t soc_centi_percent;  /* 5625 = 56.25 percent */
    uint8_t  low_latched;
} bk_fg_sample;
enum bk_charge_state { BK_LATCHED_FAULT=0, BK_TEMPORARY_FAULT=1,
                       BK_CHARGING=2, BK_DONE_OR_INACTIVE=3 };
static inline enum bk_charge_state bk_charge(int s1_high,int s2_high) {
    return (enum bk_charge_state)((!!s1_high)*2+(!!s2_high));
}
enum { BK_FG_OK=0, BK_FG_IO=-1, BK_FG_WAIT=-2, BK_FG_INVALID=-3 };
/* Retry on a later polling cycle after a wake. Never force POR or QSTRT. */
static inline int bk_fg_wake(const bk_fg_bus *b) {
    uint8_t mode;
    if (!b || !b->read || b->read(BK_FG_ADDR7,0x0a,&mode,1)) return BK_FG_IO;
    if (mode==0) return BK_FG_OK;
    if (mode!=0xc0) return BK_FG_INVALID;
    if (!b->write_byte || b->write_byte(BK_FG_ADDR7,0x0a,0)) return BK_FG_IO;
    return BK_FG_WAIT;
}
static inline int bk_fg_read(const bk_fg_bus *b,bk_fg_sample *s) {
    uint8_t v[2],soc[2],alarm,mode;
    if (!s) return BK_FG_INVALID;
    *s=(bk_fg_sample){0,0,0};
    if (!b || !b->read || b->read(BK_FG_ADDR7,0x0a,&mode,1)) return BK_FG_IO;
    if (mode) return BK_FG_WAIT;
    if (b->read(BK_FG_ADDR7,0x02,v,2) || b->read(BK_FG_ADDR7,0x04,soc,2) ||
        b->read(BK_FG_ADDR7,0x06,&alarm,1)) return BK_FG_IO;
    uint32_t raw=(uint32_t)v[0]*256u+v[1];
    uint32_t q=(uint32_t)soc[0]*256u+soc[1];
    uint32_t mv=(raw*305u+500u)/1000u;
    if (raw>16383u || mv<2500u || mv>4500u || q>25600u) return BK_FG_INVALID;
    s->millivolts=(uint16_t)mv;
    s->soc_centi_percent=(uint16_t)((q*100u+128u)/256u);
    s->low_latched=(uint8_t)(alarm>>7);
    return BK_FG_OK;
}
/* Only acknowledge after logging the event. Retain non-alert register bits. */
static inline int bk_fg_ack(const bk_fg_bus *b) {
    uint8_t value;
    if (!b || !b->read || !b->write_byte ||
        b->read(BK_FG_ADDR7,0x06,&value,1)) return BK_FG_IO;
    if ((value&0x80u) && b->write_byte(BK_FG_ADDR7,0x06,value&0x7fu)) return BK_FG_IO;
    return BK_FG_OK;
}
#endif
