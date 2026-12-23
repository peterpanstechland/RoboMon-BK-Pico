#include <stdint.h>
#include <string.h>
#include "port.h"

#define WAD_BYTES 4196020u
#define ASSET_BASE 0x400000u
#define CAPACITY 0x3fa000u
static uint8_t *wad;
static uint32_t u32(const uint8_t *v)
{
    return v[0]|(v[1]<<8)|(v[2]<<16)|((uint32_t)v[3]<<24);
}
static int extra(const uint8_t **p,const uint8_t *end,int n)
{
    if(n==15) {
        int b;
        do {
            if(*p>=end) return -1;
            b=*(*p)++;
            n+=b;
        } while(b==255);
    }
    return n;
}
/* Independent LZ4 blocks. Never allow a reference to the previous block. */
static int expand(const uint8_t *p,unsigned size,uint8_t *out,unsigned len)
{
    uint8_t *start=out,*end=out+len;
    const uint8_t *stop=p+size;
    while(p<stop) {
        unsigned token=*p++;
        int n=extra(&p,stop,token>>4);
        if(n<0 || stop-p<n || end-out<n) return -1;
        memcpy(out,p,n); p+=n; out+=n;
        if(p==stop) return out==end?0:-1;
        if(stop-p<2) return -1;
        int off=p[0]+256*p[1]; p+=2;
        if(off==0 || off>out-start) return -1;
        n=extra(&p,stop,token&15);
        if(n<0 || end-out<n+4) return -1;
        for(int i=0;i<n+4;i++,out++) *out=out[-off];
    }
    return -1;
}
int load_wad(void)
{
    uint8_t h[16];
    if(read_rom(ASSET_BASE,h,16) || memcmp(h,"RB19",4) ||
       u32(h+4)!=WAD_BYTES || u32(h+8)!=0x162b696a || u32(h+12)>CAPACITY) return 1;
    const unsigned limit=u32(h+12);
    unsigned pos=16,done=0;
    wad=port_alloc(WAD_BYTES);
    uint8_t *temp=port_alloc(33024);
    if(!wad || !temp) return 2;
    while(done<WAD_BYTES) {
        if(pos+8>limit || read_rom(ASSET_BASE+pos,h,8)) return 3;
        pos+=8;
        unsigned n=u32(h),l=u32(h+4),padded=(n+3)&~3u;
        if(!n || n>33024 || pos+padded>limit || !l || l>32768 || l>WAD_BYTES-done) return 4;
        if(read_rom(ASSET_BASE+pos,temp,padded)) return 5;
        if(expand(temp,n,wad+done,l)) return 6;
        pos+=padded; done+=l;
    }
    port_free(temp);
    if(pos!=limit || memcmp(wad,"IWAD",4)) return 7;
    uint32_t crc=~0u;
    for(unsigned i=0;i<WAD_BYTES;i++) {
        crc^=wad[i];
        for(unsigned b=0;b<8;b++) crc=(crc>>1)^(0xedb88320u & (0u-(crc&1u)));
    }
    return (~crc==0x162b696au)?0:8;
}
const uint8_t *wad_bytes(void){return wad;}
unsigned wad_size(void){return WAD_BYTES;}
