#pragma once
#include <stdint.h>
enum { N=320 };
int duplex_init(void);
int duplex_begin(void);
void duplex_end(void);
void mute_now(void);
int capture_tick(int16_t *dst,unsigned *level);
/* 1 when this frame is the user, not speaker leakage. Call after capture_tick. */
int capture_local(void);
/* Last frame captured by capture_tick: mono mix of the two mics, before AEC. */
const int16_t *capture_mono(void);
int render_tick(const int16_t *src);
/* 0 pushed, 1 if the DMA already holds a cushion, -1 on error. */
int render_play(const int16_t *src);
/* Push silence only when the amp is already on and the DMA is about to pause. */
int render_hold(void);
int render_drained(void);
void echo_delay(unsigned samples);
