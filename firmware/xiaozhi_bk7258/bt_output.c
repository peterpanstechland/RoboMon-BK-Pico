/* Only the SBC consumer owns this adapter. Never wait in a radio callback. */
#include "board.h"
#include "pc_speaker.h"
#include "bt_pcm.h"
#include "bt_bands.h"
#include "playback_gain.h"
#include <stdatomic.h>

static BtPcm converter;
static PlayGain phone;
static _Atomic unsigned peak,levels,depth;
static _Atomic int correction;
static BtBands bands;
unsigned bt_spectrum(void) { return atomic_load_explicit(&levels,memory_order_relaxed); }
extern unsigned xz_audio_volume(void);

int rm_stream_start(unsigned rate)
{
    peak=0;
    bands=(BtBands){0};
    levels=0;
    phone=(PlayGain){0};
    depth=correction=0;
    if (bt_pcm_init(&converter,rate)) return PC_INVALID;
    return pc_spk_open();
}

void rm_stream_stop(void)
{
    pc_spk_close();
    bands=(BtBands){0};
    levels=0;
    memset(&converter,0,sizeof converter);
    peak=0;
}

unsigned rm_stream_push(const int16_t *src, unsigned count, unsigned channels)
{
    int16_t pcm[BT_PCM_MAX];
    unsigned pending=pc_spk_pending();
    bt_pcm_track(&converter,pending);
    atomic_store_explicit(&depth,pending,memory_order_relaxed);
    atomic_store_explicit(&correction,converter.step-BT_NOMINAL,memory_order_relaxed);
    unsigned n=bt_pcm_convert(&converter,src,count,channels,pcm);
    if (!n) return 0;
    unsigned vol=xz_audio_volume();
    play_block(&phone,PLAY_PHONE,vol,pcm,pcm,n);
    unsigned amplitude=0;
    for (unsigned i=0;i<n;++i) {
        unsigned magnitude=pcm[i]<0 ? -(int)pcm[i] : pcm[i];
        if (amplitude<magnitude) amplitude=magnitude;
    }
    peak=amplitude;
    unsigned t=pc_now();
    for (;;) {
        int rc=pc_spk_push(pcm,n,vol);
        if (!rc) {
            /* Count accepted PCM exactly once, even after PWM backpressure. */
            unsigned next=bt_bands_update(&bands,pcm,n,bt_spectrum());
            atomic_store_explicit(&levels,next,memory_order_relaxed);
            return count;
        }
        if (rc<0 || pc_now()-t>=35) return 0;
        pc_ms(1);
    }
}

unsigned rm_peak(void) { return peak; }
unsigned bt_depth(void) { return depth; }
int bt_adjustment(void) { return correction; }
