/* Native C99 mock bus test, independent of the BK firmware SDK. */
#include "bk_battery.h"
#include <string.h>
#include <assert.h>
#include <stdio.h>
static uint8_t mem[16]={ [2]=0x32,[3]=0,[4]=56,[5]=64,[6]=0x82,[10]=0xc0 };
static int bad;
static int rd(uint8_t a, uint8_t r, uint8_t *p, uint8_t n) {
    assert(a==0x62 && r+n<=16);
    if (bad) return 1;
    memcpy(p,&mem[r],n);
    return 0;
}
static int wr(uint8_t a, uint8_t r, uint8_t v) {
    assert(a==0x62 && (r==6 || r==10));
    mem[r]=v;
    return 0;
}
int main(void) {
    const bk_fg_bus bus={rd,wr};
    bk_fg_sample s;
    assert(bk_fg_read(&bus,&s)==BK_FG_WAIT);
    assert(bk_fg_wake(&bus)==BK_FG_WAIT && mem[10]==0);
    assert(!bk_fg_wake(&bus) && !bk_fg_read(&bus,&s));
    assert(s.millivolts==3904 && s.soc_centi_percent==5625 && s.low_latched==1);
    assert(!bk_fg_ack(&bus) && mem[6]==2);
    mem[4]=100;mem[5]=0;
    assert(!bk_fg_read(&bus,&s) && s.soc_centi_percent==10000 && !s.low_latched);
    mem[5]=1;
    assert(bk_fg_read(&bus,&s)==BK_FG_INVALID && !s.millivolts);
    mem[4]=mem[5]=0;
    assert(!bk_fg_read(&bus,&s) && !s.soc_centi_percent);
    mem[2]=0xff;
    assert(bk_fg_read(&bus,&s)==BK_FG_INVALID);
    bad=1;
    assert(bk_fg_read(&bus,&s)==BK_FG_IO && bk_fg_wake(&bus)==BK_FG_IO);
    assert(bk_charge(1,1)==BK_DONE_OR_INACTIVE && bk_charge(1,0)==BK_CHARGING);
    assert(bk_charge(0,1)==BK_TEMPORARY_FAULT && bk_charge(0,0)==BK_LATCHED_FAULT);
    puts("PASS: wake, VCELL, SOC, alarm, range, NACK, STAT1/2");
    return 0;
}
