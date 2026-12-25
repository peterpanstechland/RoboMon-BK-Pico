#pragma once
#include "audio_meter.h"
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>

/* Single owner, 16 kHz, 200 ms warm-up followed by 3 s of audio.
 * samples counts int16_t elements. Supply two consecutive SAMPLES blocks
 * and two Meter structures. The optional callback runs once at the start
 * of the measured interval and should return within one block (20 ms).
 * On failure discard both channels. Wipe the buffers after playback.
 */
int pc_mic_record(int16_t *clips, size_t samples, Meter meters[2], const _Atomic bool *cancel,
                  void (*on_ready)(void));

/* Erase a mutable buffer before returning it to the PSRAM allocator. */
void pc_mic_clear(void *ptr, size_t bytes);

/* Single owner. Read interleaved LR, one 20 ms pair per successful call.
 * 1 = block, 0 = not ready, negative = hardware fault. */
int pc_mic_open(void);
int pc_mic_poll(int16_t *lr, size_t count);
/* DMA backlog at the last successful poll, in stereo sample pairs. */
unsigned pc_mic_pending_pairs(void);
/* Preserve queued speech while catching up after a user interruption. */
int pc_mic_poll_ordered(int16_t *lr, size_t count);
/* Software discards since open, in complete 20 ms stereo blocks. */
unsigned pc_mic_skipped_blocks(void);
void pc_mic_close(void);
