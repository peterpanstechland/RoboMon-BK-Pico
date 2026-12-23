#include "pipeline.h"
#include "port.h"
#include <common/bk_include.h>
#include <os/os.h>
#include <driver/spi.h>
#include <modules/pm.h>
#include <string.h>
#include <stdatomic.h>

/* Only one snapshot is in flight. The engine draws the next frame in its own
 * 8-bit framebuffer while the display task converts and pushes this one. */
static beken_semaphore_t ready,free_slot;
static beken_thread_t tx_thread,kbd_thread;
static uint8_t *image;
static uint8_t palette[768];
static uint8_t staging[960*16] __attribute__((aligned(32)));
static int use_dma,busy,tx_error;
static unsigned completed,tx_us,pack_us;
extern int pc_game_window(void);

static int transmit(void)
{
    uint64_t t=game_us();
    if(!use_dma){
        int e=pc_lcd_indexed(image,64000,palette,256);
        tx_us+=game_us()-t;
        return e;
    }
    if(pc_game_window()) return -1;
    for(unsigned i=0;i<768;i++) palette[i]&=252;
    for(unsigned base=0;base<64000;){
        unsigned n=64000-base;
        if(n>sizeof staging/3)n=sizeof staging/3;
        uint64_t a=game_us();
        uint8_t *out=staging;
        const uint8_t *src=image+base;
        for(unsigned i=0;i<n;i++){
            const uint8_t *p=palette+3u*src[i];
            *out++=*p++;*out++=*p++;*out++=*p;
        }
        uint64_t b=game_us();
        pack_us+=b-a;
        if(bk_spi_dma_write_bytes(SPI_ID_1,staging,3*n)!=BK_OK)return -1;
        tx_us+=game_us()-b;
        base+=n;
    }
    return 0;
}
static void send_worker(void *arg)
{
    (void)arg;
    for(;;){
        if(rtos_get_semaphore(&ready,BEKEN_WAIT_FOREVER)) continue;
        tx_error=transmit();
        if(!tx_error)++completed;
        rtos_set_semaphore(&free_slot);
    }
}
void sync_panel(void)
{
    if(!busy)return;
    if(rtos_get_semaphore(&free_slot,1600)!=BK_OK){
        pc_log("SPI DMA TIMEOUT");
        for(;;)pc_ms(500);
    }
    busy=0;
    if(tx_error)game_abort(-10);
}
void queue_frame(const uint8_t *p,const uint8_t *pal,int fast)
{
    sync_panel();
    memcpy(image,p,64000);
    memcpy(palette,pal,sizeof palette);
    use_dma=fast;
    busy=1;
    rtos_set_semaphore(&ready);
}
void frame_reset(void){sync_panel(); completed=tx_us=pack_us=0;}
void frame_stats(unsigned *count,unsigned *tx,unsigned *prep)
{
    sync_panel();
    *count=completed; *tx=tx_us; *prep=pack_us;
}

/* One producer, one consumer. A transport failure releases all keys. */
static pc_key events[32];
static _Atomic unsigned wr,rd,poll_us;
static void poll_worker(void *arg)
{
    (void)arg;
    for(;;){
        uint64_t start=game_us();
        pc_key k={0};
        int e=pc_keyboard_read(&k);
        poll_us=(unsigned)(game_us()-start);
        if(e)k=(pc_key){255,0};
        if(k.state && k.state!=PC_HOLD){
            unsigned i=wr;
            while(i-rd>=32)pc_ms(3);
            events[i&31]=k;
            wr=i+1;
        }
        pc_ms(e?100:1);
    }
}
int next_key(pc_key *k)
{
    unsigned i=rd;
    if(i==wr){*k=(pc_key){0};return 0;}
    *k=events[i&31]; rd=i+1;
    return k->state==255?-1:0;
}
unsigned key_poll_us(void){return poll_us;}
int start_pipeline(void)
{
    /* Same CPU-frequency request used by the SDK LCD driver. */
    if(bk_pm_module_vote_cpu_freq(PM_DEV_ID_DISP,PM_CPU_FRQ_480M)!=BK_OK)
        pc_log("DISPLAY CLOCK DEFAULT");
    image=pc_frame_alloc(64000);
    if(!image || rtos_init_semaphore(&ready,1) || rtos_init_semaphore(&free_slot,1))return -1;
    if(rtos_create_thread(&tx_thread,BEKEN_DEFAULT_WORKER_PRIORITY,"lcd_push",send_worker,5120,0))return -2;
    if(rtos_create_thread(&kbd_thread,BEKEN_DEFAULT_WORKER_PRIORITY,"key_poll",poll_worker,3584,0))return -3;
    return 0;
}
