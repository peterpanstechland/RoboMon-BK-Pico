#pragma once
#include <stdint.h>
enum { N=320 };
int duplex_init(void);
int duplex_begin(void);
int duplex_active(void);
void duplex_end(void);
void local_mic_end(void);
void mute_now(void);
int capture_tick(int16_t *dst,unsigned *level);
/* Online listen only. The speaker must be silent. */
void uplink_start(void);
void uplink_report(void);
int uplink_tick(int16_t *dst,unsigned *level);
int render_begin(void);
void render_end(void);
unsigned mic_level(unsigned ch);
/* 1 when this frame is the user, not speaker leakage. Call after capture_tick. */
int capture_local(void);
unsigned capture_reference_level(void);
unsigned capture_overlap(void);
/* 0 unknown, 1 coherent near sound, 2 suppressed onset restored. */
unsigned capture_onset(void);
void capture_probe(void);
/* Last frame captured by capture_tick: mono mix of the two mics, before AEC. */
const int16_t *capture_mono(void);
int render_tick(const int16_t *src);
/* 0 pushed, 1 if the PWM queue already holds a cushion, -1 on error. */
int render_play(const int16_t *src);
/* Push silence only when PWM is already on and the PWM queue is about to pause. */
int render_hold(void);
int render_drained(void);
void echo_delay(unsigned samples);
