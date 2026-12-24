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
