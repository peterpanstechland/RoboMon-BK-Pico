#include "port.h"
#include "mix.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>
static FILE *rom;
static int done;
static int ticks;
static unsigned sounds;
void game_sound(const char *name){assert(name[0]=='D' && name[1]=='S');mix_play(name);sounds++;}
void *port_alloc(int n) {return malloc(n);}
void port_free(void *p) {free(p);}
int read_rom(unsigned addr,void *dst,unsigned bytes){
    if(addr>=0x640000){
        FILE *tbl=fopen("tables.bin","rb");assert(tbl);
        assert(!fseek(tbl,addr-0x640000,SEEK_SET));
        int rc=fread(dst,1,bytes,tbl)!=bytes;
        fclose(tbl);return rc;
    }
    if(fseek(rom,addr-0x400000,SEEK_SET)) return 1;
    return fread(dst,1,bytes,rom)!=bytes;
}
void game_print(const char *s){fputs(s,stdout);}
void game_abort(int c){printf("ABORT %d\n",c);exit(3);}
uint64_t game_us(void){return (uint64_t)clock()*1000000/CLOCKS_PER_SEC;}
void demo_start(void){puts("START");}
void demo_end(int n,int rt){done=1;ticks=n;printf("END %d rt %d\n",n,rt);}
static void snapshot(int k) {
    char file[64];
    snprintf(file,sizeof file,"screen%d.rgb",k);
    FILE *out=fopen(file,"wb");assert(out);
    for(unsigned i=0;i<64000;i++) fwrite(game_palette()+3*game_frame()[i],1,3,out);
    fclose(out);
}
int main(void)
{
    setbuf(stdout,NULL);
    rom=fopen("assets.bin","rb");assert(rom);
    assert(!load_wad());
    FILE *f=fopen("DOOM1.WAD","rb");assert(f);
    for(unsigned i=0;i<wad_size();i++) assert(wad_bytes()[i]==fgetc(f));
    fclose(f);fclose(rom);
    puts("PASS complete WAD expansion");
    for(int map=11;map<=19;map++){
        mix_map(map);unsigned active=0;
        for(int i=0;i<11025*10;i++){
            int v=mix_one(2);assert(v>=-115 && v<=115);
            active+=v!=0;
        }
        printf("MUS E1M%d active %u\n",map-10,active);
        assert(active>11025);
    }
    mix_init();mix_play("DSPISTOL");
    int active=0;
    for(int i=0;i<11025;i++)active+=mix_one(1)!=0;
    assert(active>1500 && !mix_one(1) && !mix_one(0));
    puts("PASS 9 music tracks, pistol and mute");
    mix_rate st={0};
    int16_t block[128];
    mix_map(11);
    for(int k=0;k<3750;k++){
        mix_output(&st,2,block,128);
        for(int j=0;j<128;j++)assert(block[j]>=-29440 && block[j]<=29440);
    }
    assert(st.samples==110250 && st.phase==0 && st.nonzero>11025);
    mix_output(&st,0,block,128);
    for(int j=9;j<128;j++)assert(block[j]==0);
    puts("PASS J9 110250 source samples to 480000 frames + mute");
    game_init();
    game_launch(0);
    for(int i=0;i<200;i++) game_tick(i%3==0);
    assert(game_map()==15);snapshot(200);
    for(int m=1;m<=2;m++){
        game_launch(m);
        done=0;
        for(int i=0;i<5100 && !done;i++) {
            game_tick(1);
            if(i==100 || i==350 || i==1100 || i==5025){
                snapshot(i); printf("TIC %d X %d\n",game_tic(),game_x());
            }
        }
        assert(done && ticks==5026);
    }
    game_launch(3);
    for(int i=0;i<45;i++) game_tick(1);
    assert(game_map()==11);
    int x=game_x();
    game_key(0xad,1);
    for(int i=0;i<12;i++) game_tick(1);
    game_key(0xad,0);
    printf("walk %d -> %d\n",x,game_x());
    assert(x!=game_x());
    snapshot(9999);
    assert(sounds>50 && mix_events()>50); printf("PASS %u sound events\n",sounds);
    puts("PASS DEMO1 twice + E1M1 input");
}
