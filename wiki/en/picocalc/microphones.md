# Dual microphones

[PicoCalc](../picocalc.md) · [简体中文](../../picocalc/microphones.md) · [Online guide](https://peterpanstechland.github.io/docs/projects/2026/bk-pico/picocalc/microphones)

In `speaker` press V and wait for `TALK / 3 S` after the countdown. `PLAY 1` and `PLAY 2` replay each ADC channel in turn through both speakers. ADC channel order is independent of speaker side. For physical microphone identification, move a fixed reference source close to each port in turn.

## Capture API

```c
#include "board.h"
#include "pc_mic.h"
#include "pc_speaker.h"
#include "pc_voice_gain.h"

int replay_first_channel(void)
{
    static Meter meters[2];
    _Atomic bool cancel = false;
    pc_spk_stats stats = {0};
    size_t bytes = 2u * SAMPLES * sizeof(int16_t);
    int16_t *clips = pc_frame_alloc(bytes);
    if (!clips) return PC_IO;
    int rc = pc_mic_record(clips, 2u * SAMPLES, meters, &cancel, NULL);
    if (!rc) {
        speech_shape(clips, &meters[0], 2);
        rc = pc_spk_play(clips, SAMPLES, PC_BOTH, 2, &cancel, &stats);
    }
    pc_mic_clear(meters, sizeof meters);
    pc_mic_clear(clips, bytes);
    pc_frame_free(clips);
    return rc;
}
```

- `pc_mic_record` uses differential two-channel ADC input at 16 kHz and 16 bits. Each frame contains 320 sample pairs. Ten warm-up frames settle the DC estimator, followed by 150 measured frames. Reserve 192,000 bytes of PSRAM. The first 48,000 samples hold channel 1, followed by channel 2.
- The optional `on_ready` callback runs after warm-up. Keep it shorter than one frame. Discard the take on cancellation, timeout or overrun. Stop capture before playback and erase buffers afterwards. Serial commands cannot initiate recording.
- `CH1 / CH2` show input RMS. `OUT` shows processed RMS before digital level and the wheel. Both are PCM counts, not acoustic measurements.

## When the probe is louder than speech

In one take the input values were 222 / 208. The previous gain logic could treat continuous speech as background noise. G selects a profile for the next V. Each V captures a new take.

| Profile | Processing | Use |
| --- | --- | --- |
| 1 | Fixed gain per take | Compare against version 1.1 |
| 2, default | Low-frequency cut, presence boost and smoothed gain over about 100 ms | Confirmed clear at a usable volume on the unit |
| 3 | Higher active-speech target with soft limiting | Try for a more distant speaker |

Use P to isolate playback. If only one input fails to follow speech, inspect the acoustic opening and solder joints, then check bias and signal. Replacing both microphones restored the prototype, but that repair alone cannot isolate a component fault from a soldering fault.

[Capture](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/pc_mic.c) · [Speech processing](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/pc_voice_gain.h) · [Example](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/examples/speaker/speaker_demo.c) · [Tests](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/tests/test_voice.c)
