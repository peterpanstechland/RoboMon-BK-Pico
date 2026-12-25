/* Speaker-dependent phrase matching for the PicoCalc speaker page.
 * 16 kHz / 20 ms. No recording, network, SDK or storage dependencies. */
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

enum { WK_N=320, WK_FFT=512, WK_BANDS=18, WK_DIM=12, WK_ROWS=32,
       WK_MIN=18, WK_MAX=110, WK_END=27, WK_VERSION=1,
       WK_LEAD=3, WK_TRAIN_MIN=26, WK_PAIR_LIMIT=460 };

typedef struct {
    uint8_t frames;
    int8_t row[WK_ROWS][WK_DIM];
} WakePrint;

typedef struct {
    uint8_t version;
    WakePrint sample[2];
    uint8_t check;
} WakeRecord;

typedef struct {
    float window[WK_N], cosine[WK_FFT/2], sine[WK_FFT/2];
    float basis[WK_DIM-1][WK_BANDS];
} WakeTables;

typedef struct {
    unsigned count, voiced, gap;
    bool blocked;
    /* Store only features. Keep the silence budget separate from the
     * maximum phrase length so a slow last syllable still has room. */
    unsigned lead;
    float features[WK_MAX+WK_END][WK_DIM];
} WakeSpan;

static void wake_tables(WakeTables *t)
{
    const float pi=3.14159265f;
    for (unsigned i=0;i<WK_N;i++)
        t->window[i]=0.54f-0.46f*cosf(2*pi*i/(WK_N-1));
    for (unsigned i=0;i<WK_FFT/2;i++) {
        t->cosine[i]=cosf(2*pi*i/WK_FFT);
        t->sine[i]=-sinf(2*pi*i/WK_FFT);
    }
    for (unsigned j=1;j<WK_DIM;j++)
        for (unsigned i=0;i<WK_BANDS;i++)
            t->basis[j-1][i]=cosf(pi*j*(i+0.5f)/WK_BANDS);
}

/* Log triangular band powers, cepstral shape and an energy contour.
 * Scratch is local to a single frame on the voice task's stack. */
static void wake_features(const WakeTables *t, const int16_t *pcm, float *out)
{
    static const uint8_t edge[WK_BANDS+2]={
        3,5,8,11,15,20,26,33,41,50,61,74,89,106,126,149,175,204,229,250
    };
    float re[WK_FFT]={0}, im[WK_FFT]={0};
    float prev=0;
    for (unsigned i=0,j=0;i<WK_N;i++) {
        re[j]=(pcm[i]-0.96f*prev)*t->window[i];
        prev=pcm[i];
        unsigned bit=WK_FFT/2;
        while (j&bit) { j^=bit; bit>>=1; }
        j|=bit;
    }
    for (unsigned m=1;m<WK_FFT;m*=2) {
        unsigned step=WK_FFT/(2*m);
        for (unsigned base=0;base<WK_FFT;base+=2*m) {
            for (unsigned k=0;k<m;k++) {
                unsigned a=base+k, b=a+m;
                float c=t->cosine[k*step], s=t->sine[k*step];
                float r=c*re[b]-s*im[b], u=s*re[b]+c*im[b];
                re[b]=re[a]-r; im[b]=im[a]-u;
                re[a]+=r; im[a]+=u;
            }
        }
    }
    float powers[WK_BANDS]={0}, total=0;
    for (unsigned i=0;i<WK_BANDS;i++) {
        unsigned a=edge[i], b=edge[i+1], c=edge[i+2];
        for (unsigned k=a;k<c;k++) {
            float w=k<b ? (float)(k-a)/(b-a) : (float)(c-k)/(c-b);
            powers[i]+=w*(re[k]*re[k]+im[k]*im[k]);
        }
        total+=powers[i];
    }
    for (unsigned i=0;i<WK_BANDS;i++)
        powers[i]=logf(powers[i]+total*0.0001f+1);
    for (unsigned j=0;j<WK_DIM-1;j++) {
        float sum=0;
        for (unsigned i=0;i<WK_BANDS;i++) sum+=powers[i]*t->basis[j][i];
        out[j]=sum*(j==0?0.23f:0.333333f);
    }
    out[WK_DIM-1]=logf(1+total)*0.60f;
}

/* Fix the storage size and remove stationary mic response and gain. */
static bool wake_compress(const WakeSpan *s, WakePrint *p)
{
    unsigned n=s->count-s->gap;
    if (n<WK_MIN || n>WK_MAX || s->voiced<9 || s->voiced*4<n) return false;
    float mean[WK_DIM]={0}, variation=0;
    for (unsigned i=0;i<n;i++)
        for (unsigned j=0;j<WK_DIM;j++) mean[j]+=s->features[i][j]/n;
    p->frames=(uint8_t)n;
    for (unsigned i=0;i<WK_ROWS;i++) {
        float x=(float)i*(n-1)/(WK_ROWS-1);
        unsigned a=(unsigned)x, b=a+1<n?a+1:a;
        float frac=x-a, row[WK_DIM], norm=0;
        for (unsigned j=0;j<WK_DIM;j++) {
            float left=s->features[a?a-1:0][j], right=s->features[b+1<n?b+1:b][j];
            float mid=s->features[a][j]*(1-frac)+s->features[b][j]*frac;
            row[j]=0.70f*mid+0.15f*(left+right)-mean[j];
            norm+=row[j]*row[j];
        }
        variation+=norm;
        float scale=64.0f/sqrtf(norm+0.5f);
        for (unsigned j=0;j<WK_DIM;j++) p->row[i][j]=(int8_t)(scale*row[j]);
    }
    return variation>WK_ROWS*3;
}

/* Hang on to 60 ms of onset features. With a physical mic on a quiet
 * speaker, fricatives can predate the first loud vowel. Short transients
 * are ignored so neither a key click nor a breath cancels enrollment. */
enum { WK_SHORT=-1, WK_LONG=-2, WK_WEAK=-3 };

static int wake_feed(WakeSpan *s, const WakeTables *t, const int16_t *pcm,
                     bool voice, WakePrint *p)
{
    if (s->blocked) {
        if (voice) s->gap=0;
        else if (++s->gap>=WK_END) memset(s,0,sizeof *s);
        return 0;
    }
    if (!s->count && !voice) {
        if (s->lead==WK_LEAD) {
            memmove(s->features,s->features+1,(WK_LEAD-1)*sizeof s->features[0]);
            s->lead--;
        }
        wake_features(t,pcm,s->features[s->lead++]);
        return 0;
    }
    if (!s->count) s->count=s->lead;
    if (voice) { s->voiced++; s->gap=0; }
    else ++s->gap;
    if (s->gap>=WK_END || (s->voiced<3 && s->gap>=5)) {
        unsigned n=s->count+1-s->gap;
        int rc=0;
        if (s->voiced>=5) {
            if (n<WK_MIN) rc=WK_SHORT;
            else {
                /* Keep two frames of quiet release, excluding the long
                 * silence used to decide where the phrase ended. */
                s->count=n+2<=WK_MAX?n+2:WK_MAX;
                s->gap=0;
                rc=wake_compress(s,p)?1:WK_WEAK;
            }
        }
        memset(s,0,sizeof *s);
        return rc;
    }
    if (voice && s->count>=WK_MAX) {
        memset(s,0,sizeof *s);
        s->blocked=true;
        return WK_LONG;
    }
    wake_features(t,pcm,s->features[s->count++]);
    return 0;
}

static bool wake_length(unsigned a, unsigned b)
{
    return a>=WK_MIN && a<=WK_MAX && b>=WK_MIN && b<=WK_MAX &&
           a*5<=b*8 && b*5<=a*8;
}

/* Banded dynamic time warping. Penalize repeated rows so one vowel
 * cannot cheaply match several consecutive syllables. Lower is closer. */
static unsigned wake_distance(const WakePrint *p, const WakePrint *q)
{
    if (!wake_length(p->frames,q->frames)) return 4096;
    unsigned prev[WK_ROWS+1], row[WK_ROWS+1];
    const unsigned inf=10000000;
    prev[0]=0;
    for (unsigned i=1;i<=WK_ROWS;i++) prev[i]=inf;
    for (unsigned i=1;i<=WK_ROWS;i++) {
        row[0]=inf;
        for (unsigned k=1;k<=WK_ROWS;k++) {
            if (k>i+5 || i>k+5) { row[k]=inf; continue; }
            unsigned dist=0;
            for (unsigned j=0;j<WK_DIM;j++) {
                int d=p->row[i-1][j]-q->row[k-1][j];
                dist+=(unsigned)(d*d);
            }
            unsigned best=prev[k-1];
            if (prev[k]+80<best) best=prev[k]+80;
            if (row[k-1]+80<best) best=row[k-1]+80;
            row[k]=best+dist/8;
        }
        memcpy(prev,row,sizeof row);
    }
    return prev[WK_ROWS]/WK_ROWS;
}

/* The underlying EasyFlash blob also has a CRC. */
static uint8_t wake_checksum(const WakeRecord *r)
{
    const uint8_t *b=(const uint8_t *)r;
    uint8_t sum=0;
    for (unsigned i=0;i<sizeof *r-1;i++) sum=(uint8_t)(sum*31+b[i]);
    return sum;
}

static unsigned wake_limit(const WakeRecord *r)
{
    if (r->version!=WK_VERSION || r->check!=wake_checksum(r)) return 0;
    unsigned pair=wake_distance(&r->sample[0],&r->sample[1]);
    if (pair>WK_PAIR_LIMIT) return 0;
    unsigned limit=100+pair*4/5;
    return limit<250?250:limit>440?440:limit;
}

static bool wake_accept(unsigned a, unsigned b, unsigned limit)
{
    return limit && a+b<=limit*2 && a<=limit+85 && b<=limit+85;
}
