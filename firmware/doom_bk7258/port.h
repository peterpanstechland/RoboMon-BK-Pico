#pragma once
#include <stdint.h>
int load_wad(void);
const uint8_t *wad_bytes(void);
unsigned wad_size(void);
void *port_alloc(int bytes);
void port_free(void *ptr);
int read_rom(unsigned addr,void *dst,unsigned bytes);
void game_print(const char *s);
void game_abort(int code);
void game_sound(const char *name);
uint64_t game_us(void);
void demo_start(void);
void demo_end(int ticks,int realtime);
void game_init(void);
void game_tick(int draw);
void game_launch(int mode);
void game_key(unsigned key,int down);
const uint8_t *game_frame(void);
const uint8_t *game_palette(void);
int game_map(void);
int game_tic(void);
int game_x(void);
