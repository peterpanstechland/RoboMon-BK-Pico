#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stdatomic.h>
enum { PC_LEFT = 1, PC_RIGHT = 2, PC_BOTH = 3 };
typedef struct {
    unsigned samples, us, underrun, shadow_changes, left_edges, right_edges, same;
} pc_spk_stats;
/* Single owner. 16 kHz mono signed PCM, source may be in PSRAM. Level 1..4. */
int pc_spk_play(const int16_t *pcm, unsigned count, unsigned route, unsigned level,
                const _Atomic bool *cancel, pc_spk_stats *stats);

/* Continuous speech, 16 kHz mono on both outputs. Volume 0..25.
 * Open and close from one task. Push returns 1 for retry, <0 on error. */
int pc_spk_open(void);
unsigned pc_spk_pending(void);
int pc_spk_push(const int16_t *src, unsigned n, unsigned volume);
void pc_spk_reference(int16_t *dst, unsigned n);
/* One short, automatically released attenuation for a possible interruption. */
void pc_spk_duck(void);
void pc_spk_cut(void);
void pc_spk_close(void);
