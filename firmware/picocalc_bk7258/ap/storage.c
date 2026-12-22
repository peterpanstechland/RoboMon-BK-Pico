#include "picocalc.h"
#include <limits.h>

/* Removable card in SPI mode. Only card setup and CMD17 are exposed.
 * The 3-byte overhead of CRC7 is negligible compared with bit-banged I/O. */
static uint8_t sd(uint8_t c) { return pc_spi_byte(false,c); }
static void end(void) { pc_out(PC_SD_CS,true); sd(0xff); }
static uint8_t crc7(const uint8_t *p)
{
    uint8_t r=0;
    for (int j=0;j<5;j++) {
        uint8_t v=p[j];
        for (int b=0;b<8;b++,v<<=1) {
            r<<=1;
            if ((v^r)&0x80) r^=9;
        }
    }
    return (uint8_t)((r<<1)|1);
}
static uint16_t crc16(const uint8_t *p)
{
    uint16_t r=0;
    for (unsigned i=0;i<512;i++) {
        r^=(uint16_t)p[i]<<8;
        for (int b=0;b<8;b++) r=(uint16_t)((r<<1)^((r&0x8000)?0x1021:0));
    }
    return r;
}
static uint8_t command(unsigned n, uint32_t a)
{
    const uint8_t b[5]={0x40|n,a>>24,a>>16,a>>8,a};
    pc_out(PC_SD_CS,false);
    unsigned wait=0;
    while (sd(0xff)!=0xff) if (++wait==128) return 0xff;
    for (int i=0;i<5;i++) sd(b[i]);
    sd(crc7(b));
    for (int i=0;i<12;i++) {
        uint8_t r=sd(0xff);
        if (!(r&0x80)) return r;
    }
    return 0xff;
}
static uint32_t read32(void)
{
    uint32_t n=0;
    for (int i=0;i<4;i++) n=(n<<8)|sd(0xff);
    return n;
}
int pc_sd_open(pc_sd *c)
{
    if (!c) return PC_INVALID;
    *c=(pc_sd){0};
    if (!pc_card_present()) return PC_NO_CARD;
    pc_ms(20);
    pc_out(PC_SD_CS,true);
    for (int i=0;i<12;i++) sd(0xff);
    uint8_t r=0xff;
    for (int i=0;i<10 && r!=1;i++) { r=command(0,0); end(); pc_ms(3); }
    if (r!=1) return PC_TIMEOUT;
    r=command(8,0x1aa);
    bool v2=(r==1);
    uint32_t echo=v2?read32():0;
    end();
    if (v2 ? ((echo&0xfff)!=0x1aa) : (r!=5)) return PC_RESPONSE;
    uint32_t begin=pc_now();
    do {
        r=command(55,0); end();
        if (r>1) return PC_RESPONSE;
        r=command(41,v2?0x40000000:0); end();
        if (r==0) break;
        if (r!=1) return PC_RESPONSE;
        pc_ms(10);
    } while ((uint32_t)(pc_now()-begin)<1500);
    if (r!=0) return PC_TIMEOUT;
    r=command(58,0);
    uint32_t ocr=read32(); end();
    if (r || !(ocr&0x80000000) || !(ocr&0x00300000)) return PC_RESPONSE;
    c->block_addressed=v2 && (ocr&0x40000000);
    if (!c->block_addressed) {
        r=command(16,512); end();
        if (r) return PC_RESPONSE;
    }
    c->ready=true;
    return PC_OK;
}
int pc_sd_read(pc_sd *c, uint32_t lba, uint8_t sector[512])
{
    if (!c || !sector || !c->ready || (!c->block_addressed && lba>UINT32_MAX/512))
        return PC_INVALID;
    if (!pc_card_present()) { c->ready=false; return PC_NO_CARD; }
    int ret=PC_RESPONSE;
    if (command(17,c->block_addressed?lba:lba*512)==0) {
        uint8_t token;
        uint32_t start=pc_now();
        do { token=sd(0xff); } while (token==0xff && (uint32_t)(pc_now()-start)<350);
        if (token==0xfe) {
            for (unsigned i=0;i<512;i++) sector[i]=sd(0xff);
            uint16_t expected=(uint16_t)sd(0xff)<<8;
            expected|=sd(0xff);
            ret=(expected==crc16(sector))?PC_OK:PC_CRC;
        } else if (token==0xff) ret=PC_TIMEOUT;
    }
    end();
    if (ret) c->ready=false;
    return ret;
}

/* Identification only. No quad-mode changes, no memory writes. */
int pc_ram_id(uint8_t id[8])
{
    if (!id) return PC_INVALID;
    pc_out(PC_RAM_CS,false);
    pc_spi_byte(true,0x9f);
    for (int i=0;i<3;i++) pc_spi_byte(true,0);
    for (int i=0;i<8;i++) id[i]=pc_spi_byte(true,0);
    pc_out(PC_RAM_CS,true);
    return id[1]==0x5d ? PC_OK : PC_RESPONSE;
}
