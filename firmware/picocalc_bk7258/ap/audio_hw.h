#pragma once
#include <driver/audio_ring_buff.h>
#include <stdbool.h>
int rm_dma_open(bool tx, uint32_t fifo, dma_id_t *id, RingBufferContext *rb, void *buf,
                unsigned bytes);
void rm_dma_close(bool tx, dma_id_t *id);
int rm_start_padded(void);
unsigned rm_queued(void);
int rm_send(const int16_t *pcm, unsigned count);
int rm_drain(void);
