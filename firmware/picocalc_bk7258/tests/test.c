#include "board.h"
#include "bench.h"
#include "sbc_packet.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>

static unsigned clock_ms, command, dc, x0, y0, x1, y1, offset, total;
static uint64_t simulated_us;
uint64_t pc_microseconds(void) { return simulated_us; }
void *pc_frame_alloc(size_t n) { return malloc(n); }
void pc_frame_free(void *p) { free(p); }
static uint8_t frame[320*320*3], tx[2], response[2];
static bool fail_lcd, demo, fail_i2c, present=true, sdcs=true, highcap=true, bad_crc;
static unsigned press_count, tones, sid, nc, qi, qn, writes, last_lba, ram_n, messages;
int pc_console_test(void) { messages++; return 0; }
static uint8_t packet[6], queue[550];
static jmp_buf quit;
static unsigned joined,board_ops;
unsigned rm_get_volume(void) {return 6;}
void rm_init(void) {}
void rm_poll(void) {}
void rm_power(char *s,size_t n) {snprintf(s,n,"BK 3890MV 67%% IDLE");}
void rm_summary(char *s,size_t n) {snprintf(s,n,"W:UP B:ADV A:OFF");}
void rm_test(char op,char *s,size_t n) {assert(strchr("hblmtaezkr12+-",op)); board_ops++; rm_summary(s,n);}
int rm_scan(void) {return 0;}
int rm_ap_count(void) {return 2;}
const char *rm_ap_name(unsigned i) {return i?"Second":"First";}
int rm_join(const char *s,const char *k) {
    assert(!strcmp(s,"Second") && !strcmp(k,"12345678")); joined++;return 0;
}

int pc_hw_setup(void) { return 0; }
uint32_t pc_now(void) { return clock_ms; }
void pc_log(const char *s) { if (demo) printf("SIMULATED / %s\n",s); }
void pc_ms(unsigned n) { clock_ms+=n; }
bool pc_card_present(void) { return present; }
void pc_out(unsigned pin,bool v) {
    if (pin==PC_LCD_DC) dc=v;
    else if (pin==PC_SD_CS) { sdcs=v; nc=qi=qn=0; }
    else if (pin==PC_RAM_CS && !v) ram_n=0;
}
int pc_lcd_tx(const uint8_t *p, size_t n)
{
    if (fail_lcd) return PC_IO;
    simulated_us+=n; /* Deterministic 1 us/byte model. No hardware timing assumed. */
    if (!dc) { assert(n==1); command=*p; offset=0; return 0; }
    switch (command) {
    case 0x36: assert(n==1 && *p==0x48); break;
    case 0x3a: assert(n==1 && *p==0x66); break;
    case 0x2a: assert(n==4); x0=p[0]*256+p[1]; x1=p[2]*256+p[3]; break;
    case 0x2b: assert(n==4); y0=p[0]*256+p[1]; y1=p[2]*256+p[3]; break;
    case 0x2c:
        assert(x0<=x1 && y0<=y1 && x1<320 && y1<320 && n%3==0 && n<=960);
        for (unsigned i=0;i<n;i+=3,offset++,total++) {
            unsigned x=x0+offset%(x1-x0+1), y=y0+offset/(x1-x0+1);
            assert(y<=y1);
            memcpy(frame+3*(320*y+x),p+i,3);
        }
    }
    return 0;
}
int pc_exchange(const uint8_t *p,unsigned n,uint8_t r[2])
{
    assert(n==1 || n==2);
    memcpy(tx,p,n);
    if (fail_i2c) return PC_NACK;
    if (!demo) { memcpy(r,response,2); return 0; }
    r[0]=0; r[1]=0;
    if (*p==1) r[1]=0x12;
    else if (*p==11) { r[0]=11;r[1]=0x80|82; }
    else if (*p==9) {
        static const uint8_t seq[]={0x83,0x84,0x81,0x82,0x85,0x87,0x86,
            0x88,'P',0xb1,0x88,'L','m','T','a','H','E','Z','K','R','1','2','V','B',0x90,0x89,0xb6,10,'1','2','3','4','5','6','X',8,'7','8',10,
            0xb1,'P','I','C','O'};
        if (press_count==sizeof(seq)*2) longjmp(quit,1);
        r[1]=seq[press_count/2]; r[0]=(press_count++%2)?PC_UP:PC_DOWN;
    } else { assert(*p==0x85 || *p==0x8a); r[0]=*p&127; r[1]=p[1]; }
    return 0;
}
int pc_tone(bool right,unsigned hz,unsigned ms)
{
    assert(hz==(right?880:660) && ms==85); ++tones; return 0;
}
static void put(uint8_t v) { assert(qn<sizeof queue); queue[qn++]=v; }
uint8_t pc_spi_byte(bool ram,uint8_t v)
{
    if (ram) {
        unsigned k=ram_n++;
        assert(v==(k?0:0x9f));
        return k==5?0x5d:0x0d;
    }
    if (sdcs) return 0xff;
    if (qi<qn) return queue[qi++];
    if (nc==0 && v==0xff) return 0xff;
    assert(nc<6); packet[nc++]=v;
    if (nc==6) {
        sid=packet[0]&63;
        switch (sid) {
        case 0: assert(v==0x95); put(1); break;
        case 8: assert(v==0x87); put(1); put(0); put(0); put(1); put(0xaa); break;
        case 55: put(1); break;
        case 41: put(0); break;
        case 58: put(0); put(highcap?0xc0:0x80); put(0xff); put(0x80); put(0); break;
        case 16: assert(!highcap && packet[3]==2); put(0); break;
        case 17:
            last_lba=((unsigned)packet[1]<<24)|(packet[2]<<16)|(packet[3]<<8)|packet[4];
            put(0); put(0xff); put(0xfe);
            for (int i=0;i<512;i++) put(0xff);
            put(0x7f); put(bad_crc?0:0xa1); /* CCITT, 512 * FF, init 0 */
            break;
        default: writes++; assert(0);
        }
    }
    return 0xff;
}

int main(void)
{
    assert(pc_lcd_init()==0 && clock_ms>=400);
    const uint16_t rgb[]={0xf800,0x07e0,0x001f,0xffff};
    assert(pc_lcd_blit(318,318,2,2,rgb,4)==0 && total==4);
    assert(!memcmp(frame+(318*320+318)*3,(uint8_t[]){252,0,0,0,252,0},6));
    assert(!memcmp(frame+sizeof frame-6,(uint8_t[]){0,0,252,252,252,252},6));
    assert(pc_lcd_fill(319,0,2,1,0)==PC_INVALID);
    assert(pc_lcd_blit(0,0,2,2,rgb,3)==PC_INVALID);
    assert(pc_lcd_fill(0,0,0,2,0)==PC_INVALID);
    fail_lcd=true; assert(pc_lcd_fill(0,0,1,1,0)==PC_IO); fail_lcd=false;
    pc_profile perf;
    unsigned sent=total;
    assert(pc_lcd_benchmark(&perf)==0 && perf.frames==12 && perf.gametics==0);
    assert(perf.wall_us==12*192011 && perf.lcd_us==perf.wall_us && perf.slowest_us==192011);
    assert(total==sent+13*320*200 && x0==0 && y0==60 && x1==319 && y1==259);
    assert(!memcmp(frame+3*320*60,(uint8_t[]){252,252,252},3));
    assert(!memcmp(frame+3*(320*65+280),(uint8_t[]){252,0,0},3));
    assert(!memcmp(frame+3*(320*245+5),(uint8_t[]){0,252,0},3));
    assert(!memcmp(frame+3*(320*65+35),(uint8_t[]){0,0,252},3));
    assert(pc_profile_rate100(12,perf.wall_us)==521 && !pc_profile_rate100(8,0));
    assert(pc_lcd_indexed(frame,63999,frame,256)==PC_INVALID);
    assert(pc_lcd_indexed(frame,64000,frame,255)==PC_INVALID);
    pc_profile_start(&perf,false);
    sent=total;
    for (int i=0;i<35;i++) assert(!pc_profile_frame(&perf,NULL,0,NULL,0));
    simulated_us+=1000000;
    assert(!pc_profile_finish(&perf,35) && !perf.lcd_us && sent==total);
    assert(pc_profile_rate100(perf.gametics,perf.wall_us)==3500);
    assert(pc_profile_finish(&perf,35)==PC_INVALID);
    pc_profile_start(&perf,true);
    fail_lcd=true;
    assert(pc_profile_frame(&perf,frame,64000,frame,256)==PC_IO);
    assert(pc_profile_finish(&perf,1)==PC_IO && !perf.frames);
    fail_lcd=false;
    puts("PASS indexed palette / centered window / 12 frames / no-blit / timing / LCD failure");
    pc_key k; pc_battery b; uint8_t v;
    for (int i=0;i<=3;i++) {
        response[0]=i; response[1]=0xb4;
        assert(pc_keyboard_read(&k)==0 && tx[0]==9 && k.state==i && k.code==0xb4);
    }
    response[0]=4; assert(pc_keyboard_read(&k)==PC_RESPONSE);
    fail_i2c=true; assert(pc_keyboard_read(&k)==PC_NACK && k.state==0); fail_i2c=false;
    response[0]=11; response[1]=0x80|97;
    assert(pc_read_battery(&b)==0 && b.charging && b.percent==97 && tx[0]==11);
    response[1]=127; assert(pc_read_battery(&b)==PC_RESPONSE);
    response[0]=10; response[1]=64;
    assert(pc_light(true,64,&v)==0 && v==64 && tx[0]==0x8a && tx[1]==64);
    response[0]=5; assert(pc_light(false,64,&v)==0 && tx[0]==0x85);
    assert(pc_light(false,0,&v)==PC_INVALID && pc_light(true,255,&v)==PC_INVALID);
    assert(pc_beep(true,0,20)==PC_INVALID);
    pc_sd c; uint8_t sector[512],id[8];
    assert(pc_ram_id(id)==0 && ram_n==12);
    assert(pc_sd_open(&c)==0 && c.block_addressed);
    assert(pc_sd_read(&c,7,sector)==0 && last_lba==7 && sdcs);
    bad_crc=true; assert(pc_sd_read(&c,0,sector)==PC_CRC && !c.ready && sdcs); bad_crc=false;
    highcap=false;
    assert(pc_sd_open(&c)==0 && !c.block_addressed);
    assert(pc_sd_read(&c,7,sector)==0 && last_lba==7*512);
    present=false; assert(pc_sd_read(&c,0,sector)==PC_NO_CARD && !c.ready);
    assert(pc_sd_open(&c)==PC_NO_CARD && writes==0);
    present=highcap=true;
    char summary[48];
    pc_health(summary,sizeof summary);
    assert(strstr(summary,"SD OK RAM OK") && writes==0);
    demo=true;
    const uint8_t sbc[]={0x9c,0xbd,53,0};
    assert(rm_sbc_length(sbc,119,44100)==119);
    assert(!rm_sbc_length(sbc,118,44100) && !rm_sbc_length(sbc,119,48000));
    assert(!rm_sbc_length(sbc,0,44100));
    if (!setjmp(quit)) pc_run();
    assert(joined==1 && board_ops==14);
    assert(tones==2 && messages==1 && writes==0 && total>320*320 && sdcs);
    FILE *fp=fopen("panel.rgb","wb");
    assert(fp && fwrite(frame,1,sizeof frame,fp)==sizeof frame);
    fclose(fp);
    puts("PASS LCD + keyboard + battery + lights + sound + SD + RAM ID + demo");
    return 0;
}
