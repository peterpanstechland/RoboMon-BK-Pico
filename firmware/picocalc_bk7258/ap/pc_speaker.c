#include "board.h"
#include <common/bk_include.h>
#include <driver/gpio.h>
#include <driver/timer.h>
#include <driver/pwm.h>
#include "gpio_driver.h"
#include "timer_ll.h"
#include "pwm_ll_macro_def.h"
#include "pc_speaker.h"
#include "pc_pwm_duty.h"
#include <string.h>

#if !CONFIG_PWM_V1PX || CONFIG_PWM_USE_DEFAULT_GPIO_MAP || !(CONFIG_TIMER_SUPPORT_ID_BITS & 8)
#error "Requires BK7258 AP PWM v1, project GPIO table and AP timer 3"
#endif
_Static_assert(PC_AUDIO_L == 22 && PC_AUDIO_R == 23, "EVT R1 audio pinout");
_Static_assert(ATOMIC_INT_LOCK_FREE == 2, "ISR must not block");
enum { RING = 2048, MASK = RING - 1 };
#define UNIT PWM_HW_ID_0
#define SAMPLE_TIMER TIMER_ID3
static uint16_t fifo[RING];
static _Atomic unsigned pushed, consumed;
static unsigned total;
static volatile unsigned starved, changes;
static uint32_t previous;
static bool streaming;
enum { REF_RING = 1024, REF_MASK = REF_RING - 1 };
static _Atomic unsigned played[REF_RING], clocked;
static _Atomic unsigned discard, parking;
static PcStreamTail quiet_tail;
static unsigned last_duty;
static _Atomic unsigned duck_requested;
static unsigned duck_remaining;

static void stream_irq(void)
{
    unsigned i = atomic_load_explicit(&consumed, memory_order_relaxed);
    unsigned w = atomic_load_explicit(&pushed, memory_order_acquire);
    unsigned cut = atomic_load_explicit(&discard, memory_order_acquire);
    if (cut) {
        atomic_store_explicit(&consumed, w, memory_order_release);
        atomic_store_explicit(&discard, 0, memory_order_release);
        i = w;
    }
    unsigned duty = SPK_CENTER;
    if (atomic_load_explicit(&duck_requested,memory_order_acquire)) {
        atomic_store_explicit(&duck_requested,0,memory_order_release);
        duck_remaining=PC_DUCK_TOTAL;
    }
    if (cut || atomic_load_explicit(&parking,memory_order_relaxed))
        duck_remaining=0;
    if (i != w) {
        quiet_tail.idle = 0;
        duty = fifo[i & MASK];
        if (duck_remaining && i>=SPK_RAMP)
            duty=pc_duck_duty(duty,duck_remaining);
        atomic_store_explicit(&consumed, i + 1, memory_order_release);
    } else {
        duty = pc_idle_duty(&quiet_tail, last_duty, cut,
                            atomic_load_explicit(&parking, memory_order_acquire));
    }
    if (duck_remaining) --duck_remaining;
    last_duty = duty;
    pwm_ll_set_ccr4_value(UNIT, duty);
    unsigned p = atomic_load_explicit(&clocked, memory_order_relaxed);
    atomic_store_explicit(&played[p & REF_MASK], p < SPK_RAMP ? SPK_CENTER : duty,
                          memory_order_relaxed);
    atomic_store_explicit(&clocked, p + 1, memory_order_release);
}


/* Producer stages all PSRAM reads and scaling in thread context. TIM2
 * owns a single compare sequence shared by PWM2 and PWM3. Change only
 * CCR4, latched by the next carrier period. Leave ARR, CCR5/6 alone. */
static void sample_irq(timer_id_t id)
{
    (void)id;
    if (streaming) {
        stream_irq();
        return;
    }
    unsigned i = atomic_load_explicit(&consumed, memory_order_relaxed);
    if (i == total)
        return;
    unsigned actual = pwm_ll_get_ccr4_shad_value(UNIT);
    if (actual != previous)
        changes++;
    previous = actual;
    if (i == atomic_load_explicit(&pushed, memory_order_acquire)) {
        starved++;
        pwm_ll_set_ccr4_value(UNIT, SPK_CENTER);
        return;
    }
    pwm_ll_set_ccr4_value(UNIT, fifo[i & MASK]);
    atomic_store_explicit(&consumed, i + 1, memory_order_release);
}

static void refill(const int16_t *src, unsigned n, unsigned level)
{
    unsigned limit = atomic_load_explicit(&consumed, memory_order_acquire) + RING;
    if (limit > total)
        limit = total;
    unsigned w = atomic_load_explicit(&pushed, memory_order_relaxed);
    while (w < limit) {
        fifo[w & MASK] = pc_compare(src, n, w, level);
        ++w;
    }
    atomic_store_explicit(&pushed, w, memory_order_release);
}

static const gpio_id_t pin[2] = {GPIO_22, GPIO_23};
static const pwm_chan_t channel[2] = {PWM_ID_2, PWM_ID_3};
/* PWM2/3 are reserved by this application. The SDK deinit path disables
 * the GPIO output even if the caller already drove it low. Instead keep
 * the peripheral allocated, park BOTH pads before stopping TIM2 and
 * never release the audio input into a high-impedance or pull-up state.
 * BK7258: bit 5 pull enabled (bit 4 clear = down), output latch 0,
 * bit 3 clear = GPIO output enabled. AF selector programmed by init
 * persists when bit 6 is clear. No other pin owner is allowed here. */
enum { PARK_LOW = 0x20u, ROUTE_PWM = 0xECu };
static unsigned prepared;
static int park(unsigned active)
{
    int rc = 0;
    for (unsigned i = 0; i < 2; i++)
        if (active & (1u << i)) {
            if (bk_gpio_set_value(pin[i], PARK_LOW) != BK_OK ||
                (bk_gpio_get_value(pin[i]) & 0x7eu) != PARK_LOW)
                rc = 48;
        }
    for (unsigned i = 0; i < 2; i++)
        if (active & (1u << i)) {
            if (bk_pwm_stop(channel[i]) != BK_OK)
                rc = 48;
        }
    if (active)
        pwm_ll_set_pwm_cr1_cen2(UNIT, 0);
    return rc;
}

/* Sample the pads themselves, separate from checking the shadow register.
 * Diagnostic counts only, not a calibrated duty measurement. */
static void observe(pc_spk_stats *s)
{
    unsigned old = 0;
    for (unsigned i = 0; i < 512; i++) {
        unsigned a = bk_gpio_get_value(GPIO_22) & 1u;
        unsigned b = bk_gpio_get_value(GPIO_23) & 1u;
        unsigned state = a | (b << 1);
        if (i) {
            s->left_edges += (state ^ old) & 1u;
            s->right_edges += ((state ^ old) >> 1) & 1u;
        }
        s->same += a == b;
        old = state;
    }
}

/* Start only after the producer has provided a complete bias ramp. */
static int start_output(unsigned route, uint64_t *start)
{
    if (bk_pwm_driver_init() != BK_OK || bk_timer_driver_init() != BK_OK)
        return 41;
    /* A previous reply can leave the sample timer enabled. Stopping it here
     * lets the next utterance open instead of failing the whole turn. */
    if (bk_timer_get_enable_status() & (1u << SAMPLE_TIMER)) {
        bk_timer_stop(SAMPLE_TIMER);
        if (bk_timer_get_enable_status() & (1u << SAMPLE_TIMER))
            return 42;
    }
    unsigned active = 0;
    int rc = 43;
    bool running = false;
    const pwm_init_config_t setup = {.period_cycle = SPK_PERIOD, .duty_cycle = SPK_MIN};
    for (unsigned i = 0; i < 2; i++)
        if (route & (1u << i)) {
            unsigned bit = 1u << i;
            if (!(prepared & bit)) {
                if (bk_pwm_init(channel[i], &setup) != BK_OK)
                    goto end;
                prepared |= bit;
            }
            active |= bit;
            if (bk_gpio_set_value(pin[i], PARK_LOW) != BK_OK)
                goto end;
        }
    pwm_ll_set_ccr4_value(UNIT, SPK_PERIOD - SPK_MIN);
    for (unsigned i = 0; i < 2; i++)
        if ((active & (1u << i)) && bk_pwm_start(channel[i]) != BK_OK)
            goto end;
    pc_ms(2);
    if (pwm_ll_get_tim2_arr_shad_value(UNIT) != SPK_PERIOD - 1) {
        rc = 44;
        goto end;
    }
    /* All GPIO changes below are single-register writes. Enable the
     * alternate function only once the carrier has settled at the floor. */
    for (unsigned i = 0; i < 2; i++)
        if (active & (1u << i)) {
            if (bk_gpio_set_value(pin[i], ROUTE_PWM) != BK_OK)
                goto end;
        }
    /* SDK selects XTAL and installs callback. Pause before shortening
     * the period. Direct 1625 ticks avoids rounding 62.5 us to integer us. */
    rc = 45;
    if (bk_timer_start(SAMPLE_TIMER, 1, sample_irq) != BK_OK)
        goto end;
    running = true;
    if (bk_timer_disable(SAMPLE_TIMER) != BK_OK || bk_timer_get_period(SAMPLE_TIMER) != 26000)
        goto end;
    timer_ll_set_end_count((timer_hw_t *)SOC_TIMER0_REG_BASE, SAMPLE_TIMER, SPK_QUANTUM);
    if (bk_timer_get_period(SAMPLE_TIMER) != SPK_QUANTUM)
        goto end;
    *start = pc_microseconds();
    if (bk_timer_enable(SAMPLE_TIMER) != BK_OK)
        goto end;
    return 0;
end:
    if (running)
        bk_timer_stop(SAMPLE_TIMER);
    park(active);
    return rc;
}

int pc_spk_play(const int16_t *pcm, unsigned n, unsigned route, unsigned level,
                const _Atomic bool *cancel, pc_spk_stats *s)
{
    if (streaming || !s || !cancel)
        return 40;
    memset(s, 0, sizeof *s);
    if (!pcm || !n || n > SPK_HZ * 10 || route < 1 || route > 3 || !level || level > 4)
        return 40;
    if (*cancel)
        return 14;
    total = n + 2 * SPK_RAMP;
    pushed = consumed = starved = changes = previous = 0;
    refill(pcm, n, level);
    uint64_t t;
    bool checked = false;
    int rc = start_output(route, &t);
    if (rc)
        return rc;
    while (consumed < total) {
        if (*cancel) {
            rc = 14;
            break;
        }
        if (pc_microseconds() - t > 250000 + total * 1000000ull / SPK_HZ) {
            rc = 46;
            break;
        }
        refill(pcm, n, level);
        if (!checked && consumed >= SPK_RAMP + 200) {
            observe(s);
            checked = true;
        }
        pc_ms(2);
    }
    s->us = (unsigned)(pc_microseconds() - t);
    if (!rc && (starved || changes < 100 || s->us + 5000 < total * 1000000ull / SPK_HZ ||
                s->us > total * 1000000ull / SPK_HZ + 60000))
        rc = 47;
    bk_timer_stop(SAMPLE_TIMER);
    s->samples = consumed > SPK_RAMP ? consumed - SPK_RAMP : 0;
    if (s->samples > n)
        s->samples = n;
    s->underrun = starved;
    s->shadow_changes = changes;
    if (!rc) {
        pc_ms(3);
        if (pwm_ll_get_ccr4_shad_value(UNIT) != SPK_PERIOD - SPK_MIN)
            rc = 49;
    }
    int parked = park(route);
    if (!rc)
        rc = parked;
    for (unsigned i = 0; i < RING; i++)
        ((volatile uint16_t *)fifo)[i] = 0;
    return rc;
}

/* Single producer. Open once per reply. A cut drops pending speech without
 * discharging the coupling capacitors in the middle of a listening turn. */
int pc_spk_open(void)
{
    if (streaming)
        return 0;
    for (unsigned i = 0; i < SPK_RAMP; ++i)
        fifo[i] = pc_compare(NULL, 0, i, 1);
    for (unsigned i = 0; i < REF_RING; ++i)
        played[i] = SPK_CENTER;
    last_duty = SPK_CENTER;
    quiet_tail = (PcStreamTail){0};
    duck_requested=duck_remaining=0;
    clocked = consumed = discard = parking = 0;
    pushed = SPK_RAMP;
    streaming = true;
    uint64_t start;
    int rc = start_output(PC_BOTH, &start);
    if (rc)
        streaming = false;
    return rc;
}

unsigned pc_spk_pending(void)
{
    return streaming ? pushed - consumed : 0;
}

int pc_spk_push(const int16_t *src, unsigned n, unsigned volume)
{
    if (!streaming || !src || !n || n > RING || volume > 25)
        return -1;
    if (discard || pc_spk_pending() > RING - n)
        return 1;
    unsigned w = pushed;
    for (unsigned i = 0; i < n; ++i)
        fifo[(w + i) & MASK] = pc_live_compare(src[i], volume);
    atomic_store_explicit(&pushed, w + n, memory_order_release);
    return 0;
}

void pc_spk_reference(int16_t *dst, unsigned n)
{
    unsigned end = atomic_load_explicit(&clocked, memory_order_acquire);
    for (unsigned i = 0; i < n; ++i) {
        unsigned duty = played[(end - n + i) & REF_MASK];
        dst[i] = streaming ? (SPK_CENTER - (int)duty) * 32768 / SPK_CENTER : 0;
    }
}

void pc_spk_duck(void)
{
    if (streaming && clocked>=SPK_RAMP && !discard && !parking)
        atomic_store_explicit(&duck_requested,1,memory_order_release);
}

void pc_spk_cut(void)
{
    if (streaming && clocked >= SPK_RAMP)
        discard = 1;
}

void pc_spk_close(void)
{
    if (!streaming)
        return;
    /* Let the startup curve finish even if the first packet was cancelled. */
    uint32_t t = pc_now();
    while (clocked < SPK_RAMP && pc_now() - t < 125)
        pc_ms(1);
    pc_spk_cut();
    while (discard && pc_now() - t < 140)
        pc_ms(1);
    pc_ms(6);
    if (!discard) {
        parking = 1;
        unsigned w = pushed;
        for (unsigned i = 0; i < SPK_RAMP; ++i)
            fifo[(w + i) & MASK] = pc_compare(NULL, 0, SPK_RAMP + i, 1);
        pushed = w + SPK_RAMP;
        t = pc_now();
        while (pc_spk_pending() && pc_now() - t < 140)
            pc_ms(1);
    }
    bk_timer_stop(SAMPLE_TIMER);
    park(PC_BOTH);
    streaming = false;
    memset(fifo, 0, sizeof fifo);
    for (unsigned i = 0; i < REF_RING; ++i)
        played[i] = 0;
}
