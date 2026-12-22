#pragma once
#include <stdint.h>
enum { N=320 };
int duplex_init(void);
int duplex_begin(void);
void duplex_end(void);
void mute_now(void);
int capture_tick(int16_t *dst,unsigned *level);
int render_tick(const int16_t *src);
void echo_delay(unsigned samples);
