#pragma once
#include "picocalc.h"
int panel_speed(unsigned hz);
int start_pipeline(void);
void sync_panel(void);
void queue_frame(const uint8_t *p,const uint8_t *pal,int fast);
void frame_reset(void);
void frame_stats(unsigned *count,unsigned *tx,unsigned *prep);
int next_key(pc_key *k);
unsigned key_poll_us(void);
void sound_init(void);
int sound_cycle(void);
void sound_announce(int mode);
void sound_report(void);
void sound_test(void);
void sound_probe(void);
int sound_gain(int step);
void sound_map(int map);
void sound_suspend(int muted);
