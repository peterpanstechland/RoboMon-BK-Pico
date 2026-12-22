#include "picocalc.h"

#define TRY(f) do { int e_ = (f); if (e_) return e_; } while(0)
static int cmd(uint8_t op, const uint8_t *p, unsigned n)
{
    pc_out(PC_LCD_DC, false);
    int e = pc_lcd_tx(&op, 1);
    pc_out(PC_LCD_DC, true);
    return (e || !n) ? e : pc_lcd_tx(p, n);
}

/* Factory 320x320 panel. RGB666 on the wire, MADCTL MX+BGR. */
int pc_lcd_init(void)
{
    static const struct { uint8_t op, n, data[15]; } init[] = {
        {0xe0,15,{0,3,9,8,0x16,10,0x3f,0x78,0x4c,9,10,8,0x16,0x1a,15}},
        {0xe1,15,{0,0x16,0x19,3,15,5,0x32,0x45,0x46,4,14,13,0x35,0x37,15}},
        {0xc0,2,{0x17,0x15}}, {0xc1,1,{0x41}}, {0xc5,3,{0,0x12,0x80}},
        {0x36,1,{0x48}}, {0x3a,1,{0x66}}, {0xb0,1,{0}}, {0xb1,1,{0xa0}},
        {0x21,0,{0}}, {0xb4,1,{2}}, {0xb6,3,{2,2,0x3b}}, {0xb7,1,{0xc6}},
        {0xe9,1,{0}}, {0xf7,4,{0xa9,0x51,0x2c,0x82}}
    };
    pc_out(PC_LCD_RST, true); pc_ms(20);
    pc_out(PC_LCD_RST, false); pc_ms(30);
    pc_out(PC_LCD_RST, true); pc_ms(150);
    for (unsigned i=0; i<sizeof(init)/sizeof(*init); ++i)
        TRY(cmd(init[i].op, init[i].data, init[i].n));
    TRY(cmd(0x11, NULL, 0)); pc_ms(125);
    TRY(cmd(0x29, NULL, 0)); pc_ms(125);
    return cmd(0x36, (const uint8_t[]){0x48}, 1);
}

static int window(unsigned x, unsigned y, unsigned w, unsigned h)
{
    if (x>=PC_WIDTH || y>=PC_HEIGHT || !w || !h || w>PC_WIDTH-x || h>PC_HEIGHT-y)
        return PC_INVALID;
    unsigned r=x+w-1, b=y+h-1;
    uint8_t cols[4]={x>>8,x,r>>8,r}, rows[4]={y>>8,y,b>>8,b};
    TRY(cmd(0x2a,cols,4)); TRY(cmd(0x2b,rows,4));
    return cmd(0x2c,NULL,0);
}

static void encode(uint8_t *p, uint16_t c)
{
    p[0]=((c>>8)&0xf8) | ((c>>13)&4);
    p[1]=(c>>3)&0xfc;
    p[2]=((c<<3)&0xf8) | ((c>>2)&4);
}
static uint8_t scan[PC_WIDTH*3];
int pc_lcd_fill(unsigned x, unsigned y, unsigned w, unsigned h, uint16_t c)
{
    TRY(window(x,y,w,h));
    for (unsigned i=0;i<w;++i) encode(scan+3*i,c);
    while (h--) TRY(pc_lcd_tx(scan,w*3));
    return PC_OK;
}
int pc_lcd_blit(unsigned x, unsigned y, unsigned w, unsigned h, const uint16_t *p, size_t count)
{
    if (!p || !w || h>count/w) return PC_INVALID;
    TRY(window(x,y,w,h));
    while (h--) {
        for (unsigned i=0;i<w;++i) encode(scan+3*i,*p++);
        TRY(pc_lcd_tx(scan,w*3));
    }
    return PC_OK;
}

int pc_lcd_indexed(const uint8_t *p, size_t bytes, const uint8_t *rgb, size_t colors)
{
    if (!p || !rgb || bytes<320u*200 || colors<256) return PC_INVALID;
    TRY(window(0,60,320,200));
    for (unsigned y=0;y<200;y++) {
        uint8_t *dst=scan;
        for (unsigned x=0;x<320;x++) {
            const uint8_t *c=rgb+3u*(*p++);
            *dst++=c[0]&0xfc;
            *dst++=c[1]&0xfc;
            *dst++=c[2]&0xfc;
        }
        TRY(pc_lcd_tx(scan,sizeof scan));
    }
    return PC_OK;
}

int pc_keyboard_version(uint8_t *version)
{
    uint8_t r[2];
    if (!version) return PC_INVALID;
    TRY(pc_exchange((const uint8_t[]){1},1,r));
    if (r[0]!=0 || r[1]==0xff) return PC_RESPONSE;
    *version=r[1]; return PC_OK;
}
int pc_keyboard_read(pc_key *ev)
{
    if (!ev) return PC_INVALID;
    *ev=(pc_key){0};
    uint8_t r[2];
    TRY(pc_exchange((const uint8_t[]){9},1,r));
    if (r[0]>PC_UP) return PC_RESPONSE;
    ev->state=r[0]; ev->code=r[1];
    return PC_OK;
}
int pc_read_battery(pc_battery *v)
{
    if (!v) return PC_INVALID;
    uint8_t r[2];
    TRY(pc_exchange((const uint8_t[]){0x0b},1,r));
    if (r[0]!=0x0b || (r[1]&127)>100) return PC_RESPONSE;
    v->percent=r[1]&127; v->charging=(r[1]&128)!=0;
    return PC_OK;
}
int pc_light(bool keyboard, uint8_t level, uint8_t *actual)
{
    uint8_t r[2], reg=keyboard?10:5;
    if (!actual || level>240 || (!keyboard && level<16)) return PC_INVALID;
    TRY(pc_exchange((const uint8_t[]){(uint8_t)(0x80|reg),level},2,r));
    if (r[0]!=reg) return PC_RESPONSE;
    *actual=r[1]; return PC_OK;
}
int pc_beep(bool right, unsigned hz, unsigned ms)
{
    if (hz<250 || hz>3000 || !ms || ms>250) return PC_INVALID;
    return pc_tone(right,hz,ms);
}
