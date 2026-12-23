/* Minimal MUS sequencer and sampled effects. No filesystem in the audio task. */
#include "mix.h"
#include "port.h"
#include <string.h>
typedef struct {const uint8_t *p; unsigned n;} lump;
static unsigned le16(const uint8_t *p){return p[0]+256u*p[1];}
static unsigned le32(const uint8_t *p){return le16(p)+(le16(p+2)<<16);}
static lump lookup(const char *name)
{
    const uint8_t *w=wad_bytes();
    unsigned off=le32(w+8),n=le32(w+4);
    if(off>wad_size() || n>(wad_size()-off)/16)return (lump){0};
    while(n){
        const uint8_t *it=w+off+(--n)*16;
        if(strncmp((const char*)it+8,name,8))continue;
        unsigned start=le32(it),sz=le32(it+4);
        if(start<=wad_size() && sz<=wad_size()-start)return (lump){w+start,sz};
    }
    return (lump){0};
}
typedef struct {const uint8_t *p;int left,step;} sample;
typedef struct {unsigned phase,inc,age; int amp,release;uint8_t ch,key;} voice;
static sample fx[4];
static unsigned effects,nextfx,nextnote;
static voice poly[8];
static uint8_t velocity[16],instrument[16];
static const uint8_t *song,*cur,*end;
static int wait_samples;
static unsigned seed=31;
/* Phase increment at nominal 11025 Hz. */
static const uint32_t pitch[128]={3185015u,3374406u,3575058u,3787642u,4012867u,4251485u,4504291u,4772130u,5055896u,5356535u,5675051u,6012507u,6370030u,6748811u,7150117u,7575285u,8025735u,8502970u,9008582u,9544261u,10111792u,10713070u,11350103u,12025015u,12740059u,13497623u,14300233u,15150569u,16051469u,17005939u,18017165u,19088521u,20223584u,21426141u,22700205u,24050030u,25480119u,26995246u,28600467u,30301139u,32102938u,34011878u,36034330u,38177043u,40447168u,42852281u,45400411u,48100060u,50960238u,53990491u,57200933u,60602278u,64205876u,68023757u,72068660u,76354085u,80894335u,85704563u,90800821u,96200119u,101920476u,107980983u,114401866u,121204555u,128411753u,136047513u,144137319u,152708170u,161788671u,171409126u,181601643u,192400238u,203840952u,215961966u,228803732u,242409110u,256823506u,272095026u,288274639u,305416341u,323577341u,342818251u,363203285u,384800477u,407681904u,431923931u,457607465u,484818220u,513647012u,544190053u,576549277u,610832681u,647154683u,685636503u,726406571u,769600953u,815363807u,863847862u,915214929u,969636441u,1027294024u,1088380105u,1153098554u,1221665363u,1294309365u,1371273005u,1452813141u,1539201906u,1630727614u,1727695724u,1830429858u,1939272882u,1939272882u,1939272882u,1939272882u,1939272882u,1939272882u,1939272882u,1939272882u,1939272882u,1939272882u,1939272882u,1939272882u,1939272882u,1939272882u,1939272882u,1939272882u,1939272882u};
void mix_init(void){memset(fx,0,sizeof fx);memset(poly,0,sizeof poly);song=cur=end=0;wait_samples=0;}
unsigned mix_events(void){return effects;}
void mix_play(const char *name)
{
    lump f=lookup(!strcmp(name,"DSCHGUN")?"DSPISTOL":name);
    if(f.n<10 || le16(f.p)!=3)return;
    unsigned rate=le16(f.p+2),size=le32(f.p+4);
    if(size>f.n-8 || (rate!=11025 && rate!=22050))return;
    unsigned slot=nextfx++%4;
    for(unsigned i=0;i<4;i++)if(fx[i].left<=0){slot=i;break;}
    fx[slot]=(sample){f.p+8,(int)size,rate==22050?2:1};
    effects++;
}
void mix_map(int level)
{
    mix_init();
    if(level<11 || level>19)return;
    char name[]="D_E1M1"; name[5]='0'+level%10;
    lump f=lookup(name);
    if(f.n<16 || memcmp(f.p,"MUS\x1a",4))return;
    unsigned len=le16(f.p+4),start=le16(f.p+6);
    if(!len || start>f.n || len>f.n-start)return;
    song=cur=f.p+start;end=cur+len;
    memset(velocity,90,sizeof velocity);memset(instrument,0,sizeof instrument);
}
static void note(unsigned ch,unsigned key)
{
    unsigned i=nextnote++%8;
    for(unsigned j=0;j<8;j++)if(!poly[j].amp){i=j;break;}
    poly[i]=(voice){.inc=pitch[key],.amp=velocity[ch]*256,.ch=ch,.key=key};
}
static void sequence(void)
{
    /* MUS delays are variable-length groups in 1/140 s. */
    for(int guard=0;guard<128 && cur && cur<end;guard++){
        unsigned ev=*cur++,ch=ev&15,type=(ev>>4)&7;
        if(type==6){cur=song;memset(poly,0,sizeof poly);wait_samples=78;return;}
        if(cur>=end)break;
        unsigned a=*cur++;
        if(type==0){
            for(unsigned i=0;i<8;i++)if(poly[i].ch==ch && poly[i].key==a)poly[i].release=1;
        }else if(type==1){
            if(a&128){if(cur>=end)break;velocity[ch]=*cur++&127;}
            note(ch,a&127);
        }else if(type==4){
            if(cur>=end)break;
            unsigned b=*cur++;
            if(!a)instrument[ch]=b;
        }else if(type!=2 && type!=3)break;
        if(ev&128){
            unsigned t=0,b;
            do{
                if(cur>=end || t>4096){cur=0;return;}
                b=*cur++;t=t*128+(b&127);
            }while(b&128);
            wait_samples=(int)((t*315u+2u)/4u);
            if(wait_samples)return;
        }
    }
    cur=0;
}
static int music(void)
{
    if(--wait_samples<=0)sequence();
    int out=0;
    for(unsigned i=0;i<8;i++){
        voice *v=&poly[i];
        if(!v->amp)continue;
        ++v->age;v->phase+=v->inc;
        int x=v->phase>>24;
        int tri=(x<128?x:255-x)*2-127;
        if(v->ch==15){
            seed=1664525*seed+1013904223;
            tri=(v->key==35||v->key==36)?((v->age%128)<64?85:-85):((int)(seed>>24)-128);
            v->amp-=36;
        }else{
            unsigned inst=instrument[v->ch];
            if(inst>=24 && inst<40)tri=(tri+(x-128))/2;
            if(v->release)v->amp-=68;
            else if(v->amp>9000)v->amp-=3;
        }
        if(v->amp<0)v->amp=0;
        out+=(tri*v->amp)>>19;
    }
    return out;
}
int mix_one(int mode)
{
    if(!mode)return 0;
    int x=(mode==2 && cur)?music():0;
    for(unsigned i=0;i<4;i++){
        sample *s=&fx[i];
        if(s->left>0){
            x+=((int)*s->p-128)/2;
            s->left-=s->step;
            if(s->left>0)s->p+=s->step;
        }
    }
    return x>115?115:x< -115?-115:x;
}

/* The SPI display and I2S use the 98.304 MHz APLL. 11025/48000 = 147/640.
 * Keep the fractional sample position across DMA packets. */
void mix_output(mix_rate *st,int mode,int16_t *out,unsigned count)
{
    for(unsigned i=0;i<count;i++){
        st->phase+=147;
        if(st->phase>=640){
            st->phase-=640;
            st->from=st->to;
            int v=mix_one(mode);
            if(st->tone){
                --st->tone;
                int x=st->tone&15;
                v=(st->tone&2048)?((x<8?x:15-x)*6-21):0;
            }
            st->to=v;
            st->samples++;
            if(v)st->nonzero++;
        }
        int p=(int)st->phase;
        out[i]=(int16_t)((st->from*(640-p)+st->to*p)*256/640);
    }
}
