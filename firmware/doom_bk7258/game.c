/* Engine is compiled separately to keep SDK macros out of the port. */
#include "port.h"
#include <string.h>
#define DOOM_IMPLEMENTATION
#include "ported.h"

typedef struct {unsigned pos; int open;} memory_file;
static memory_file files[4];

static void *open_rom(const char *path,const char *mode)
{
    const char *file=strrchr(path,'/');
    file=file?file+1:path;
    if(mode[0]!='r' || strcmp(file,"doom1.wad")) return 0;
    for(int i=0;i<4;i++) if(!files[i].open) {
        files[i].open=1; files[i].pos=0;
        return &files[i];
    }
    return 0;
}
static void close_rom(void *f){ if(f) ((memory_file*)f)->open=0; }
static int read_bytes(void *f,void *dst,int n)
{
    memory_file *m=f;
    if(!m || !m->open || !dst || n<=0 || m->pos>wad_size()) return 0;
    if((unsigned)n>wad_size()-m->pos) n=(int)(wad_size()-m->pos);
    memcpy(dst,wad_bytes()+m->pos,n);
    m->pos+=n; return n;
}
static int no_write(void *f,const void *p,int n){ (void)f;(void)p;(void)n;return 0; }
static int seek_bytes(void *f,int offset,doom_seek_t origin)
{
    memory_file *m=f;
    if(!m || !m->open) return -1;
    int64_t pos=(origin==DOOM_SEEK_CUR?m->pos:origin==DOOM_SEEK_END?wad_size():0u)+(int64_t)offset;
    if(pos<0 || pos>wad_size()) return -1;
    m->pos=(unsigned)pos;
    return 0;
}
static int position(void *f){ return f?(int)((memory_file*)f)->pos:-1; }
static int eof_rom(void *f){ return !f || ((memory_file*)f)->pos>=wad_size(); }
static void clock_now(int *s,int *us)
{
    uint64_t t=game_us();
    *s=1+(int)(t/1000000);
    *us=(int)(t%1000000);
}
static void *checked_alloc(int size)
{
    void *p=port_alloc(size>0?size:8);
    if(!p) {game_print("ALLOCATION FAILED\n"); game_abort(-2);}
    return p;
}
static char *home_dir(const char *name){(void)name;return ".";}
static void load_tables(void)
{
    /* Exact 32-bit lookup tables from the pinned engine, outside code flash. */
    void *targets[]={finesine,finetangent,tantoangle};
    unsigned sizes[]={sizeof finesine,sizeof finetangent,sizeof tantoangle};
    unsigned addr=0x640000;
    uint32_t crc=~0u;
    for(unsigned i=0;i<3;i++) {
        if(read_rom(addr,targets[i],sizes[i])) game_abort(-5);
        const uint8_t *p=(uint8_t*)targets[i];
        for(unsigned j=0;j<sizes[i];j++){
            crc^=p[j];
            for(unsigned b=0;b<8;b++) crc=(crc>>1)^(0xedb88320u & (0u-(crc&1u)));
        }
        addr+=sizes[i];
    }
    if(~crc!=TABLE_CRC) game_abort(-6);
}
void game_init(void)
{
    load_tables();
    static char a[]="doom",b[]="-nosound";
    static char *args[]={a,b,0};
    doom_set_print(game_print);
    doom_set_malloc(checked_alloc,port_free);
    doom_set_file_io(open_rom,close_rom,read_bytes,no_write,seek_bytes,position,eof_rom);
    doom_set_gettime(clock_now);
    doom_set_exit(game_abort);
    doom_set_getenv(home_dir);
    doom_init(2,args,DOOM_FLAG_HIDE_MOUSE_OPTIONS|DOOM_FLAG_HIDE_SOUND_OPTIONS|DOOM_FLAG_HIDE_MUSIC_OPTIONS);
}
void game_launch(int mode)
{
    /* 0 is attract playback, 1 and 2 are timed, 3 enters E1M1. */
    timingdemo=false;
    if(demoplayback) G_CheckDemoStatus();
    advancedemo=false; singledemo=false; singletics=true;
    M_ClearMenus();
    paused=false;
    gametic=maketic=0;
    eventhead=eventtail=0;
    memset(gamekeydown,0,sizeof gamekeydown);
    if(mode==3) G_DeferedInitNew(sk_medium,1,1);
    else if(mode==1 || mode==2) G_TimeDemo("demo1");
    else G_DeferedPlayDemo("demo1");
}
void game_tick(int draw)
{
    nodrawers=!draw;
    doom_force_update();
}
void game_key(unsigned k,int down)
{
    if(down) doom_key_down((doom_key_t)k);
    else doom_key_up((doom_key_t)k);
}
const uint8_t *game_frame(void){return screens[0];}
const uint8_t *game_palette(void){return screen_palette;}
int game_map(void){return gameepisode*10+gamemap;}
int game_tic(void){return gametic;}
int game_x(void){return players[0].mo?players[0].mo->x:0;}
