#pragma once
#include <stdint.h>
/* Validate frame bounds before passing a single frame to the hardware decoder. */
static inline unsigned rm_sbc_length(const uint8_t *p,unsigned avail,unsigned rate)
{
    static const unsigned hz[]={16000,32000,44100,48000};
    if (avail<4 || p[0]!=0x9c || hz[p[1]>>6]!=rate) return 0;
    unsigned mode=(p[1]>>2)&3,bands=(p[1]&1)?8:4,blocks=4*(1+((p[1]>>4)&3));
    unsigned channels=mode?2:1,pool=p[2];
    if (pool<2 || pool>250 || pool>bands*(mode<2?16:32)) return 0;
    unsigned bits=blocks*pool*(mode==1?2:1)+(mode==3?bands:0);
    unsigned bytes=4+bands*channels/2+(bits+7)/8;
    return bytes<=avail?bytes:0;
}
