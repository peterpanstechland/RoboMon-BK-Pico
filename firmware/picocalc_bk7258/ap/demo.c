#include "board.h"
#include "bench.h"
#include "pc_font.h"
#include <stdio.h>
#include <string.h>

enum { NIGHT=0x0863, WHITE=0xef9c, MINT=0x57f6, DIM=0x9516, GOLD=0xfeaa };
static bool lcd;
static uint8_t screen=160, keys=32;
static char history[24];
static unsigned pos;
static enum { HOME, BOARD, SCAN, PASSWORD, PERF } page;
static void banner(void);
static void info(void);
static char pass[64],ssid[33];
static unsigned selected,used;
static int shown=-2;
static void check_lcd(int status)
{
    if (status) { lcd=false; pc_log("LCD transfer failed"); }
}
static void label(int y, unsigned size, uint16_t fg, const char *text)
{
    static uint16_t stripe[288*4];
    if (!lcd) return;
    for (int row=0;row<7 && lcd;row++) {
        for (unsigned x=0;x<288;x++) stripe[x]=NIGHT;
        for (unsigned i=0;text[i] && (i+1)*6*size<=288;i++) {
            const uint8_t *g=glyph((unsigned char)text[i]);
            for (int col=0;col<5;col++) if ((g[col]>>row)&1)
                for (unsigned k=0;k<size;k++) stripe[(6*i+col)*size+k]=fg;
        }
        for (unsigned k=1;k<size;k++) memcpy(stripe+k*288,stripe,288*sizeof(uint16_t));
        check_lcd(pc_lcd_blit(16,y+row*size,288,size,stripe,288*size));
    }
}
static void report(const char *s, bool bad)
{
    pc_log(s);
    label(286,2,bad?GOLD:MINT,s);
}
void rm_progress(const char *phase,unsigned block,unsigned a,unsigned b)
{
    if (page!=BOARD) return;
    char line[36];
    if (block) snprintf(line,sizeof line,"%s %u / %u %u",phase,block,a,b);
    else snprintf(line,sizeof line,"%s / ESC STOP",phase);
    label(286,2,GOLD,line);
}
static void storage_test(void)
{
    static uint8_t buf[512];
    pc_sd c;
    int e=pc_sd_open(&c);
    if (!e) e=pc_sd_read(&c,0,buf);
    if (e==PC_NO_CARD) report("SD / NO CARD",true);
    else if (e==PC_CRC) report("SD / CRC ERROR",true);
    else if (e) report("SD / READ FAILED",true);
    else report(c.block_addressed?"SDHC/XC / LBA0 CRC OK":"SDSC / LBA0 CRC OK",false);
}
/* Check the live buses without displaying or saving sector contents. */
void pc_health(char *result,size_t n)
{
    char s[112];
    pc_sd card;
    pc_battery battery={0};
    uint8_t bios=0,id[8]={0},sector[512];
    int k=pc_keyboard_version(&bios),b=pc_read_battery(&battery);
    int r=pc_ram_id(id),sd=pc_sd_open(&card);
    if (!sd) sd=pc_sd_read(&card,0,sector);
    volatile uint32_t *mem=pc_frame_alloc(64*1024);
    bool ok=mem!=NULL;
    if (mem) {
        for (unsigned pass=0;pass<2;pass++) {
            uint32_t pattern=pass?0x55555555u:0xaaaaaaaau;
            for (unsigned i=0;i<16384;i++) mem[i]=i^pattern;
            for (unsigned i=0;i<16384;i++) if (mem[i]!=(i^pattern)) ok=false;
        }
        pc_frame_free((void *)mem);
    }
    snprintf(s,sizeof s,"HEALTH / LCD %u KBD_RC %d BIOS %02X BAT_RC %d BAT %u",
             (unsigned)lcd,k,(unsigned)bios,b,(unsigned)battery.percent);
    pc_log(s);
    snprintf(s,sizeof s,"STORAGE / PSRAM64K %u SD_RC %d RAM_RC %d ID %02X%02X",
             (unsigned)ok,sd,r,(unsigned)id[0],(unsigned)id[1]);
    pc_log(s);
    snprintf(result,n,"SYS %s SD %s RAM %s",!lcd || k || b || !ok?"ERR":"OK",
             sd==PC_NO_CARD?"NA":sd?"ERR":"OK",r?"ERR":"OK");
}
static void panel(void)
{
    char text[40];
    if (page!=BOARD) {
        label(168,2,DIM,"");
        if (page!=HOME) label(146,3,MINT,"WI-FI");
    }
    if (page==HOME) {
        label(188,2,WHITE,history);
        label(222,2,DIM,"F1/2 LIGHT F3/4 SOUND");
        label(242,2,DIM,"F5 SD  F6 RAM  F7 UART");
        label(262,2,MINT,"F8 BK F9 WIFI F10 BLE");
    } else if (page==BOARD) {
        snprintf(text,sizeof text,"J9 %u V- B+ P LCD H SYS",rm_get_volume());
        label(146,2,MINT,text);
        label(160,1,DIM,"");
        label(168,2,DIM,"E LEVEL Z ZERO K PROBE");
        label(188,2,GOLD,"R REC 1 MIC1 2 MIC2");
        rm_power(text,sizeof text); label(222,2,MINT,text);
        rm_summary(text,sizeof text); label(242,2,WHITE,text);
        label(262,2,DIM,"L LED M MIC T TONE A BT");
    } else if (page==SCAN) {
        label(188,2,WHITE,"");
        int n=rm_ap_count();
        shown=n;
        if (n<=0) snprintf(text,sizeof text,"%s",n?"SCANNING...":"NO AP / F9 RETRY");
        else snprintf(text,sizeof text,"WIFI %u/%d  UP/DOWN",selected+1,n);
        label(222,2,MINT,text);
        label(242,2,WHITE,n>0?rm_ap_name(selected):"");
        label(262,2,DIM,"ENTER JOIN  D DISCONNECT");
    } else {
        label(188,2,WHITE,"");
        label(222,2,MINT,"PASSWORD / ENTER JOIN");
        snprintf(text,sizeof text,"HIDDEN / %u CHARS",used);
        label(242,2,WHITE,text);
        label(262,2,DIM,"ESC CANCEL  BS DELETE");
    }
}
static void wipe_key(void)
{
    volatile char *p=pass;
    for (unsigned i=0;i<sizeof pass;i++) p[i]=0;
    used=0;
}
static void calibration(void)
{
    pc_profile profile;
    char buf[40];
    page=PERF;
    check_lcd(pc_lcd_fill(0,0,320,320,NIGHT));
    label(12,2,MINT,"LCD TEST / 320 X 200");
    label(35,2,DIM,"12 FRAMES / RGB666");
    if (!lcd || pc_lcd_benchmark(&profile)) {
        report("LCD TEST FAILED / ESC",true);
        return;
    }
    unsigned fps=pc_profile_rate100(profile.frames,profile.wall_us);
    snprintf(buf,sizeof buf,"LCD %u.%02u FPS / ESC",fps/100,fps%100);
    label(272,2,MINT,buf);
    snprintf(buf,sizeof buf,"AVG %u MAX %u MS",(unsigned)(profile.lcd_us/profile.frames/1000),
             (unsigned)(profile.slowest_us/1000));
    label(295,2,WHITE,buf);
}
static bool board_key(uint8_t code)
{
    char text[40];
    if (page==PERF) {
        if (code==0xb1) { page=HOME; banner(); info(); }
        return true;
    }
    if (code==0xb1 && page!=HOME) {
        wipe_key(); page=HOME; label(146,3,MINT,"BOARD 2.5"); panel(); report("HOME",false); return true;
    }
    if (page==PASSWORD) {
        if (code==10 || code==13) {
            int e=rm_join(ssid,pass);
            wipe_key(); page=BOARD;
            report(e?"CHECK KEY / JOIN ERROR":"WIFI / JOINING",e!=0);
        } else if (code==8 && used) pass[--used]=0;
        else if (code>=32 && code<=126 && used<63) pass[used++]=(char)code;
        panel(); return true;
    }
    if (code==0x88) {page=page==BOARD?HOME:BOARD; if (page==HOME) label(146,3,MINT,"BOARD 2.5"); panel();report("ESC / HOME",false);return true;}
    if (code==0x89) {
        selected=0; page=SCAN;
        int e=rm_scan();panel();report(e?"SCAN BUSY / ERROR":"ESC / CANCEL",e!=0);return true;
    }
    if (code==0x90) {page=BOARD;rm_test('b',text,sizeof text);panel();report(text,false);return true;}
    if (page==SCAN) {
        int n=rm_ap_count();
        if (code=='d' || code=='D') {rm_test('d',text,sizeof text);page=BOARD;report(text,false);}
        else if (n>0) {
            if (code==0xb5) selected=(selected+n-1)%n;
            if (code==0xb6) selected=(selected+1)%n;
            if (code==10 || code==13) {
                snprintf(ssid,sizeof ssid,"%.32s",rm_ap_name(selected));
                wipe_key(); page=PASSWORD;
            }
        }
        panel();return true;
    }
    if (page==BOARD) {
        if (code>='A' && code<='Z') code+=32;
        if (code=='p') { calibration(); return true; }
        if (code=='v') code='-';
        if (code=='b') code='+';
        if (code && strchr("hlmtaezkr12+-",code)) {
            rm_test(code,text,sizeof text);report(text,strstr(text,"ERROR")!=NULL);
        }
        panel();return true;
    }
    return false;
}
static void action(uint8_t code)
{
    char s[32];
    int e=0;
    uint8_t id[8]={0}, v=0;
    switch (code) {
    case 0x81: case 0x82: {
        bool k=code==0x82;
        unsigned level=k?(keys>=192?0:keys+32):(screen>=224?48:screen+32);
        e=pc_light(k,(uint8_t)level,&v);
        if (!e) {
            if (k) keys=v; else screen=v;
            snprintf(s,sizeof s,"%s LIGHT / %u",k?"KEY":"LCD",(unsigned)v);
            report(s,false);
        } else report("LIGHT / I2C ERROR",true);
        break;
    }
    case 0x83: case 0x84:
        e=pc_beep(code==0x84,code==0x83?660:880,85);
        report(e?"PWM ERROR":(code==0x83?"LEFT / 660 HZ":"RIGHT / 880 HZ"),e!=0);
        break;
    case 0x85: storage_test(); break;
    case 0x86:
        e=pc_ram_id(id);
        snprintf(s,sizeof s,"RAM ID %02X %02X / %s",(unsigned)id[0],(unsigned)id[1],e?"CHECK":"MATCH");
        report(s,e!=0); break;
    case 0x87:
        e=pc_console_test();
        report(e?"UART2 ERROR":"UART2 TX / 115200",e!=0);
        break;
    case 8: if (pos) history[--pos]=0; break;
    case 10: case 13: case 0xb1: pos=0; history[0]=0; break;
    default:
        if (code>=32 && code<=126) {
            if (pos==sizeof(history)-1) {
                memmove(history,history+1,pos-1); pos--;
            }
            history[pos++]=(char)code; history[pos]=0;
        }
    }
    label(188,2,WHITE,history);
}
static void info(void)
{
    char s[32], v[8]="--";
    uint8_t ver=0;
    pc_battery b;
    if (!pc_keyboard_version(&ver)) snprintf(v,sizeof v,"%02X",(unsigned)ver);
    int e=pc_read_battery(&b);
    if (!e) snprintf(s,sizeof s,"BIOS %s   BAT %3u%% %c",v,(unsigned)b.percent,b.charging?'+':' ');
    else snprintf(s,sizeof s,"BIOS %s   BAT --",v);
    label(112,2,e?GOLD:DIM,s);
    pc_log(s);
}
static void banner(void)
{
    const uint16_t bars[]={0xf800,0xffe0,0x07e0,0x07ff,0x001f,0xf81f,0xffff,0x0000};
    if (lcd) check_lcd(pc_lcd_fill(0,0,320,320,NIGHT));
    label(16,2,MINT,"ROBOMON / BK7258    A9.5");
    label(42,4,WHITE,"PICO CALC");
    for (unsigned i=0;i<8 && lcd;i++)
        check_lcd(pc_lcd_fill(16+i*36,83,36,14,bars[i]));
    label(146,3,MINT,"BOARD 2.5");
    panel();
}
void pc_run(void)
{
    pc_log("ROBOMON / BK7258 / PICOCALC");
    rm_init();
    if (pc_hw_setup()) { pc_log("GPIO/SPI SETUP FAILED"); return; }
    lcd=pc_lcd_init()==PC_OK;
    if (!lcd) pc_log("LCD INIT IO ERROR");
    else pc_log("LCD 320x320 / INIT OK");
    banner();
    if (pc_light(false,screen,&screen)) report("CHECK KEYBOARD BUS",true);
    else report("I2C ACK / CHECK RGB",false);
    info();
    uint32_t tick=pc_now();
    uint32_t refresh=tick;
    pc_key prev={0};
    bool offline=false;
    for (;;) {
        rm_poll();
        if ((page==BOARD && pc_now()-refresh>=1000) ||
            (page==SCAN && shown!=rm_ap_count())) { panel(); refresh=pc_now(); }
        pc_key k;
        int e=pc_keyboard_read(&k);
        if (e) {
            if (page==PASSWORD) { wipe_key(); page=HOME; panel(); }
            if (!offline && page!=PERF) report("I2C ERROR / RETRY",true);
            offline=true; pc_ms(250);
        } else {
            if (offline) {
                if (page!=PERF) { report("I2C RECOVERED",false); info(); }
                offline=false;
            }
            if (k.state==PC_DOWN && board_key(k.code)) { prev=k; continue; }
            if (page==HOME && k.state && (k.state!=PC_HOLD || k.code!=prev.code || prev.state!=PC_HOLD)) {
                char s[28];
                const char *state=k.state==PC_DOWN?"DOWN":k.state==PC_UP?"UP":"HOLD";
                snprintf(s,sizeof s,"%-4s   0X%02X",state,(unsigned)k.code);
                pc_log(s); label(146,3,MINT,s);
                if (k.state==PC_DOWN) action(k.code);
                prev=k;
            }
        }
        if (page!=PERF && (uint32_t)(pc_now()-tick)>=10000) { info(); tick=pc_now(); }
        pc_ms(2);
    }
}
