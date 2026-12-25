#pragma once
#include <stdint.h>
#include <stdatomic.h>
#include <string.h>

/* Ten queued packets plus one owned by the decoder. The Bluetooth task
 * only copies the payload once. The RTOS queue transfers a pointer. */
enum { RM_QUEUE=10, RM_SLOTS=RM_QUEUE+1, RM_MTU=1024 };
typedef struct {
    unsigned generation;
    uint16_t len;
    /* The BK SBC driver fetches three bytes at the last bit position. */
    uint8_t data[RM_MTU+2];
} RmMedia;
typedef struct {
    _Atomic unsigned busy;
    RmMedia slots[RM_SLOTS];
} RmPool;
_Static_assert(ATOMIC_INT_LOCK_FREE==2 && RM_SLOTS<32,"Nonblocking SBC slots");

static inline RmMedia *rm_claim(RmPool *pool,const uint8_t *buf,unsigned len,unsigned session)
{
    if (!buf || len<5 || len>RM_MTU) return NULL;
    unsigned occupied=atomic_load_explicit(&pool->busy,memory_order_relaxed);
    for (unsigned i=0;i<RM_SLOTS;i++) {
        unsigned bit=1u<<i;
        if (occupied&bit) continue;
        if (atomic_fetch_or_explicit(&pool->busy,bit,memory_order_acquire)&bit) continue;
        RmMedia *p=pool->slots+i;
        p->len=(uint16_t)len;
        p->generation=session;
        memcpy(p->data,buf,len);
        p->data[len]=p->data[len+1]=0;
        return p;
    }
    return NULL;
}

static inline void rm_release(RmPool *pool,RmMedia *p)
{
    unsigned slot=(unsigned)(p-pool->slots);
    memset(p->data,0,p->len);
    atomic_fetch_and_explicit(&pool->busy,~(1u<<slot),memory_order_release);
}

/* Validate frame bounds before passing a single frame to the hardware decoder. */
static inline unsigned rm_sbc_length(const uint8_t *p,unsigned avail,unsigned rate)
{
    static const unsigned hz[]={16000,32000,44100,48000};
    if (avail<4 || p[0]!=0x9c || hz[p[1]>>6]!=rate) return 0;
    unsigned mode=(p[1]>>2)&3,bands=(p[1]&1)?8:4,blocks=4*(1+((p[1]>>4)&3));
    unsigned channels=mode?2:1,pool=p[2];
    if (pool<2 || pool>250 || pool>bands*(mode<2?16:32)) return 0;
    unsigned bits=blocks*pool*(mode==1?2:1)+(mode==3?bands:0);
    unsigned bytes=4+bands*channels/2+(bits+7)/8;
    return bytes<=avail?bytes:0;
}
