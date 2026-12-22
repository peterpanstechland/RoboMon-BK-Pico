#include "bench.h"
#include <stdio.h>

void pc_profile_start(pc_profile *p,bool display)
{
    *p=(pc_profile){.display=display,.running=true,.start_us=pc_microseconds()};
}

int pc_profile_frame(pc_profile *p,const uint8_t *pixels,size_t n,const uint8_t *rgb,size_t colors)
{
    if (!p || !p->running) return PC_INVALID;
    if (p->error) return p->error;
    if (p->display) {
        uint64_t start=pc_microseconds();
        int e=pc_lcd_indexed(pixels,n,rgb,colors);
        if (e) return p->error=e;
        uint64_t delta=pc_microseconds()-start;
        p->lcd_us+=delta;
        if (delta>p->slowest_us) p->slowest_us=delta;
    }
    ++p->frames;
    return PC_OK;
}

unsigned pc_profile_rate100(uint32_t count,uint64_t us)
{
    if (!us) return 0;
    uint64_t value=((uint64_t)count*100000000u+us/2)/us;
    return value>UINT32_MAX ? UINT32_MAX : (unsigned)value;
}

int pc_profile_finish(pc_profile *p,uint32_t gametics)
{
    if (!p || !p->running) return PC_INVALID;
    p->wall_us=pc_microseconds()-p->start_us;
    p->running=false;
    p->gametics=gametics;
    if (p->error) return p->error;
    if (!p->frames || !p->wall_us || p->lcd_us>p->wall_us) return p->error=PC_RESPONSE;
    return PC_OK;
}

/* Synthetic LCD transport calibration. A stepped RGB grid makes byte order,
 * clipping, repeated rows and tearing visible. No game logic or data. */
int pc_lcd_benchmark(pc_profile *p)
{
    enum { N=320*200, SAMPLES=12 };
    if (!p) return PC_INVALID;
    *p=(pc_profile){0};
    uint8_t *buf=pc_frame_alloc(N+768);
    if (!buf) return PC_IO;
    uint8_t *rgb=buf+N;
    for (unsigned i=0;i<256;i++) {
        rgb[3*i]=(i&0xe0)*255/224;
        rgb[3*i+1]=((i>>2)&7)*255/7;
        rgb[3*i+2]=(i&3)*85;
    }
    for (unsigned y=0;y<200;y++) for (unsigned x=0;x<320;x++) {
        unsigned c=(x/40)*32+(y/25)*4+((x%40)/10);
        if (x==0 || x==319 || !y || y==199 || x==159 || y==99) c=255;
        buf[320*y+x]=(uint8_t)c;
    }
    int e=pc_lcd_indexed(buf,N,rgb,256);
    if (!e) {
        pc_profile_start(p,true);
        for (unsigned k=0;k<SAMPLES;k++) {
            /* Small, visible white marker. Keep the palette stable. */
            unsigned x=12+24*k;
            for (unsigned y=190;y<196;y++)
                for (unsigned i=0;i<16;i++) buf[320*y+x+i]=255;
            e=pc_profile_frame(p,buf,N,rgb,256);
            if (e) break;
        }
        e=pc_profile_finish(p,0);
    }
    pc_frame_free(buf);
    if (!e) {
        char line[112];
        unsigned rate=pc_profile_rate100(p->frames,p->wall_us);
        snprintf(line,sizeof line,"LCD ONLY %u frames %u us / avg %u us / max %u us / %u.%02u FPS",
                 (unsigned)p->frames,(unsigned)p->wall_us,(unsigned)(p->lcd_us/p->frames),
                 (unsigned)p->slowest_us,rate/100,rate%100);
        pc_log(line);
    }
    return e;
}
