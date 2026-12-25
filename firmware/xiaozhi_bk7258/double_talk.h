/* On-device double-talk detector. Compare BOTH microphone paths with
 * the PWM actually clocked, then require the two mics to agree on a new
 * sound. Protect a coherent onset if the SDK suppresses both voices. */
#pragma once
#include "audio_meter.h"

/* A nearby voice can be weaker than the speaker in broadband RMS.
 * Look for frequencies which agree in phase and level at the two mics
 * and are weak in the PWM reference. One entry per 50 Hz, 150..2600 Hz.
 * The table is round(512*cos(2*pi*i/320)). */
enum { DT_BANDS=52, DT_DEC=BLOCK/2 };
_Static_assert(BLOCK==320,"16 kHz / 20 ms detector");
static const int16_t dt_cos[BLOCK]={
    512,512,512,511,510,510,508,507,506,504,502,500,498,495,493,490,487,484,480,477,
    473,469,465,461,456,452,447,442,437,431,426,420,414,408,402,396,389,383,376,369,
    362,355,348,340,333,325,317,309,301,293,284,276,268,259,250,241,232,223,214,205,
    196,187,177,168,158,149,139,129,120,110,100,90,80,70,60,50,40,30,20,10,
    0,-10,-20,-30,-40,-50,-60,-70,-80,-90,-100,-110,-120,-129,-139,-149,-158,-168,-177,-187,
    -196,-205,-214,-223,-232,-241,-250,-259,-268,-276,-284,-293,-301,-309,-317,-325,-333,-340,-348,-355,
    -362,-369,-376,-383,-389,-396,-402,-408,-414,-420,-426,-431,-437,-442,-447,-452,-456,-461,-465,-469,
    -473,-477,-480,-484,-487,-490,-493,-495,-498,-500,-502,-504,-506,-507,-508,-510,-510,-511,-512,-512,
    -512,-512,-512,-511,-510,-510,-508,-507,-506,-504,-502,-500,-498,-495,-493,-490,-487,-484,-480,-477,
    -473,-469,-465,-461,-456,-452,-447,-442,-437,-431,-426,-420,-414,-408,-402,-396,-389,-383,-376,-369,
    -362,-355,-348,-340,-333,-325,-317,-309,-301,-293,-284,-276,-268,-259,-250,-241,-232,-223,-214,-205,
    -196,-187,-177,-168,-158,-149,-139,-129,-120,-110,-100,-90,-80,-70,-60,-50,-40,-30,-20,-10,
    0,10,20,30,40,50,60,70,80,90,100,110,120,129,139,149,158,168,177,187,
    196,205,214,223,232,241,250,259,268,276,284,293,301,309,317,325,333,340,348,355,
    362,369,376,383,389,396,402,408,414,420,426,431,437,442,447,452,456,461,465,469,
    473,477,480,484,487,490,493,495,498,500,502,504,506,507,508,510,510,511,512,512,
};

typedef struct {
    int16_t window[3][DT_DEC];
    int real[DT_BANDS+1],imag[DT_BANDS+1];
    unsigned bins, rms;
} Spatial;

static inline void dt_window(const int16_t *src,int16_t *dst)
{
    for (unsigned i=0;i<DT_DEC;i++) {
        int w=512-dt_cos[2*i];
        dst[i]=(int16_t)((src[2*i]+src[2*i+1])*w/2048);
    }
}

static inline void dt_bin(const int16_t *x,unsigned k,int *re,int *im)
{
    int32_t a=0,b=0;
    unsigned p=0,q=3*BLOCK/4;
    for (unsigned i=0;i<DT_DEC;i++) {
        a+=x[i]*dt_cos[p];
        b+=x[i]*dt_cos[q];
        p+=2*k;
        q+=2*k;
        if (p>=BLOCK) p-=BLOCK;
        if (q>=BLOCK) q-=BLOCK;
    }
    *re=a/(512*DT_DEC/4);
    *im=b/(512*DT_DEC/4);
}

static inline uint64_t dt_power(int a,int b)
{
    return (uint64_t)((int64_t)a*a+(int64_t)b*b);
}

static inline void dt_spatial(Spatial *m,const int16_t *a,const int16_t *b,
                              const int16_t *ref)
{
    m->bins=m->rms=0;
    dt_window(a,m->window[0]);
    dt_window(b,m->window[1]);
    dt_window(ref,m->window[2]);
    uint64_t sum=0;
    for (unsigned k=3;k<=DT_BANDS;k++) {
        int x,y,u,v,r,t;
        m->real[k]=m->imag[k]=0;
        dt_bin(m->window[0],k,&x,&y);
        dt_bin(m->window[1],k,&u,&v);
        uint64_t total=dt_power(x,y)+dt_power(u,v);
        if (total<2*48*48 || 7*dt_power(x-u,y-v)>total) continue;
        dt_bin(m->window[2],k,&r,&t);
        if (dt_power(r,t)>total) continue;
        m->real[k]=(x+u)/2;
        m->imag[k]=(y+v)/2;
        sum+=dt_power(m->real[k],m->imag[k]);
        m->bins++;
    }
    /* Hann window and single-sided amplitude normalization. */
    m->rms=root_u64(sum/3);
}

/* Synthesize only the common bins. Leave the SDK residual in place
 * unless this estimate is clearly stronger. No change to live capture. */
static inline int dt_restore_bands(const Spatial *m,int16_t *dst,unsigned residual)
{
    if (m->bins<3 || m->rms<85 || residual*3>=m->rms) return 0;
    unsigned gain=1700*256/m->rms;
    if (gain>8*256) gain=8*256;
    for (unsigned i=0;i<BLOCK;i++) {
        int v=0;
        unsigned p=3*i%BLOCK;
        for (unsigned k=3;k<=DT_BANDS;k++) {
            unsigned q=p+3*BLOCK/4;
            if (q>=BLOCK) q-=BLOCK;
            v+=(m->real[k]*dt_cos[p]+m->imag[k]*dt_cos[q])/512;
            p+=i;
            if (p>=BLOCK) p-=BLOCK;
        }
        v=(int)((int64_t)v*gain/512);
        dst[i]=(int16_t)(v>24000?24000:v< -24000?-24000:v);
    }
    return 1;
}

enum { DT_LAG=128, DT_SPACING=5, DT_START=24, DT_END=BLOCK-8 };
typedef struct {
    unsigned floor[2], path[2], learned, envelope;
    unsigned rms[2], expected[2], echo[2], pair, far, lag;
    unsigned frames, candidates, support, spatial, band_votes, path_lag;
    int spacing, polarity;
    unsigned hints, probe_at, before, probes, foreground;
} DoubleTalk;
typedef struct {
    int16_t a[BLOCK],b[BLOCK],speaker[BLOCK+DT_LAG];
    Spatial bands;
} DoubleTalkWork;

/* Measure the same band on the three inputs. Keep the ADC and AEC
 * buffers unchanged. Discard filter startup from the comparisons. */
static inline unsigned dt_band(const int16_t *x, unsigned stride, int16_t *out, unsigned n)
{
    int dc=x[0]*256,lp=0;
    uint64_t power=0;
    for (unsigned i=0;i<n;i++) {
        int hp=x[i*stride]*256-dc;
        dc+=hp/12;
        lp+=(hp-lp)/2;
        int v=lp/256;
        if (v>32767) v=32767;
        if (v< -32768) v=-32768;
        out[i]=(int16_t)v;
        if (i>=DT_START) power+=(uint64_t)(v*v);
    }
    return root_u64(power/(n-DT_START));
}

static inline unsigned dt_norm(int64_t dot,unsigned x,unsigned y)
{
    if (!x || !y) return 0;
    uint64_t mag=dot<0?(uint64_t)-dot:(uint64_t)dot;
    unsigned q=(unsigned)((mag*256u)/((uint64_t)x*y));
    return q>256?256:q;
}

/* Q8 normalized cross-correlation. Every second sample contributes to
 * the score, but all integer sample delays are considered. */
static inline void dt_correlate(DoubleTalk *s,const DoubleTalkWork *w)
{
    uint64_t aa=0,bb=0;
    for (unsigned i=DT_START;i<DT_END;i+=2) {
        aa+=(uint64_t)(w->a[i]*w->a[i]);
        bb+=(uint64_t)(w->b[i]*w->b[i]);
    }
    unsigned a=root_u64(aa),b=root_u64(bb);
    for (int d=-DT_SPACING;d<=DT_SPACING;d++) {
        int64_t ab=0;
        uint64_t yy=0;
        for (int i=DT_START;i<DT_END;i+=2) {
            int y=w->b[i+d];
            ab+=w->a[i]*y;
            yy+=(uint64_t)(y*y);
        }
        unsigned q=dt_norm(ab,a,root_u64(yy));
        if (q>s->pair) {
            s->pair=q;
            s->spacing=d;
            s->polarity=ab<0?-1:1;
        }
    }
    if (!s->far) return;
    for (unsigned d=0;d<=DT_LAG;d++) {
        const int16_t *r=w->speaker+DT_LAG-d;
        int64_t ar=0,br=0;
        uint64_t rr=0;
        for (unsigned i=DT_START;i<DT_END;i+=2) {
            int z=r[i];
            ar+=w->a[i]*z;
            br+=w->b[i]*z;
            rr+=(uint64_t)(z*z);
        }
        unsigned p=root_u64(rr);
        unsigned qa=dt_norm(ar,a,p),qb=dt_norm(br,b,p);
        if (qa>s->echo[0]) { s->echo[0]=qa; s->lag=d; }
        if (qb>s->echo[1]) s->echo[1]=qb;
    }
}

/* If an extra source is plausible, reduce the actual speaker level briefly.
 * This never opens the uplink. A sustained, balanced mic signal despite a
 * large drop in the played reference can then contribute ordinary votes. */
static inline int dt_probe(DoubleTalk *s)
{
    if (s->probe_at && s->frames-s->probe_at<50) return 0;
    unsigned a=s->rms[0],b=s->rms[1];
    unsigned corr=s->echo[0]>s->echo[1]?s->echo[0]:s->echo[1];
    int common=s->pair>=200 && corr<126 && (3*a>=s->expected[0] || 3*b>=s->expected[1]);
    int credible=(s->support && s->pair>=174) || (s->spatial && s->pair>=116) || common;
    int hit=s->learned>=8 && s->far>=1100 && a>=75 && b>=75 &&
            a<=2*b && b<=2*a && credible;
    s->hints=((s->hints<<1)|hit)&7u;
    if (!hit || __builtin_popcount(s->hints)<2) return 0;
    s->hints=0;
    s->probe_at=s->frames;
    s->before=s->far;
    s->probes++;
    return 1;
}

static inline int dt_foreground(const DoubleTalk *s)
{
    unsigned age=s->frames-s->probe_at;
    if (!s->probe_at || age<3 || age>10 || 3*s->far>s->before) return 0;
    unsigned a=s->rms[0],b=s->rms[1];
    return a>=70 && b>=70 && 3*a<=5*b && 3*b<=5*a && s->pair>=206 &&
           (s->far<90 || (s->echo[0]<132 && s->echo[1]<132));
}

/* Return 0 (no evidence), 1 (probable) or 2 (strong). A missing mic,
 * stale DMA block or a single noisy channel may never establish overlap.
 * Learn two separate acoustic paths from the opening of each reply. */
static inline unsigned dt_frame(DoubleTalk *s,DoubleTalkWork *w,
                                const int16_t *lr,const int16_t *history)
{
    s->frames++;
    s->spatial=w->bands.bins=w->bands.rms=0;
    s->echo[0]=s->echo[1]=s->pair=s->support=s->lag=0;
    s->rms[0]=dt_band(lr,2,w->a,BLOCK);
    s->rms[1]=dt_band(lr+1,2,w->b,BLOCK);
    s->far=dt_band(history,1,w->speaker,BLOCK+DT_LAG);
    s->envelope=s->envelope*4/5;
    if (s->envelope<s->far) s->envelope=s->far;
    unsigned a=s->rms[0],b=s->rms[1];
    if (a>=16 && b>=16) dt_correlate(s,w);
    if (s->envelope<180) {
        s->expected[0]=s->expected[1]=0;
        for (unsigned ch=0;ch<2;ch++) {
            unsigned a=s->rms[ch],f=s->floor[ch];
            if (!f) f=12;
            if (a<2*f+10) f=(7*f+a+4)/8;
            s->floor[ch]=f<6?6:f>60?60:f;
        }
        return 0;
    }
    unsigned both=1,rise=1,strong=1;
    for (unsigned ch=0;ch<2;ch++) {
        unsigned x=s->rms[ch],f=s->floor[ch]?s->floor[ch]:12;
        unsigned e=(s->path[ch]*s->envelope+2048)/4096;
        s->expected[ch]=e;
        if (x<3*f+14) both=0;
        if (x<e+e/3+f) rise=0;
        if (x<2*e+f) strong=0;
    }
    unsigned corr=s->echo[0]>s->echo[1]?s->echo[0]:s->echo[1];
    if (s->learned>=8 && both && a<3*b && b<3*a && s->pair>=145) {
        if (strong && corr<136 && s->pair>=174) s->support=2;
        else if (rise && corr<106) s->support=1;
    }
    /* Track the acoustic delay only when the far end is dominant.
     * A coherent foreground must not pull the reference toward itself. */
    if (s->far>=480 && s->echo[0]>=140 && s->lag && !s->support) {
        if (!s->path_lag && s->lag<=64) s->path_lag=s->lag;
        else if (s->lag+16>=s->path_lag && s->lag<=s->path_lag+16)
            s->path_lag=(3*s->path_lag+s->lag+2)/4;
    }
    if (s->learned>=8 && both && s->far>=180) {
        unsigned d=s->path_lag?s->path_lag:32;
        dt_spatial(&w->bands,w->a,w->b,w->speaker+DT_LAG-d);
        unsigned p=w->bands.rms;
        if (w->bands.bins>=3 && p>=85 && 6*p>=a) s->spatial=1;
        if (s->spatial && w->bands.bins>=4 && p>=135 && 3*p>=a &&
            5*p>=b && (corr<210 || (w->bands.bins>=6 && corr<248)) &&
            !s->support) {
            s->support=1;
            s->band_votes++;
        }
    }
    if (s->support) s->candidates++;
    /* Update only from reference-bearing audio. Freeze on near speech.
     * The envelope covers both the direct path and short reflected tails. */
    if (s->far>=480 && (!s->probe_at || s->frames-s->probe_at>13) && !s->support &&
        (s->learned<8 || corr>=92 || !rise || !both)) {
        for (unsigned ch=0;ch<2;ch++) {
            unsigned ratio=s->rms[ch]*4096u/s->envelope;
            if (ratio>4096) ratio=4096;
            unsigned weight=s->learned<8?s->learned:15;
            s->path[ch]=(s->path[ch]*weight+ratio+weight/2)/(weight+1);
        }
        if (s->learned<255) s->learned++;
    }
    return s->support;
}

/* This path affects pre-roll only. Neither the gate nor the AEC adapts
 * from the repaired signal. In particular, a near-silent AEC result on
 * its own is never evidence for a new speaker. */
static inline int dt_near(const DoubleTalk *s)
{
    unsigned a=s->rms[0],b=s->rms[1];
    if (s->pair<184 || a<32 || b<32 || 3*a>5*b || 3*b>5*a) return 0;
    if (s->echo[0]>=134 || s->echo[1]>=134) return 0;
    return s->far<180 || s->support ||
           (s->pair>=208 && 2*a>s->expected[0] && 2*b>s->expected[1]);
}

/* Align the two band-limited mic signals. Project out the component
 * along the known playback reference before restoring a suppressed
 * syllable. The projection is fitted only on the valid central window. */
static inline int dt_sum(const DoubleTalk *s,const DoubleTalkWork *w,int i)
{
    int j=i+s->spacing;
    return j<0 || j>=BLOCK?w->a[i]:(w->a[i]+s->polarity*w->b[j])/2;
}

static inline int dt_recover(const DoubleTalk *s,const DoubleTalkWork *w,
                             int16_t *dst,unsigned residual)
{
    if (!dt_near(s) || residual*5u>=s->rms[0]+s->rms[1]) return 0;
    const int16_t *r=w->speaker+DT_LAG-s->lag;
    int64_t dot=0,power=0;
    for (int i=DT_START;i<DT_END;i++) {
        dot+=dt_sum(s,w,i)*r[i];
        power+=r[i]*r[i];
    }
    int scale=power>BLOCK*32*32?(int)(dot*4096/power):0;
    if (scale>4096) scale=4096;
    if (scale< -4096) scale=-4096;
    unsigned peak=1;
    for (int i=0;i<BLOCK;i++) {
        int v=dt_sum(s,w,i)-scale*r[i]/4096;
        unsigned mag=v<0?-v:v;
        if (mag>peak) peak=mag;
    }
    unsigned gain=8800u*256/(s->rms[0]+s->rms[1]);
    if (gain>10*256) gain=10*256;
    if (gain>24000u*256/peak) gain=24000u*256/peak;
    for (int i=0;i<BLOCK;i++) {
        int v=dt_sum(s,w,i)-scale*r[i]/4096;
        int edge=i<BLOCK-1-i?i:BLOCK-1-i;
        int mix=edge<12?edge:12;
        dst[i]=(int16_t)((v*(int)gain/256*mix+dst[i]*(12-mix))/12);
    }
    return 1;
}
