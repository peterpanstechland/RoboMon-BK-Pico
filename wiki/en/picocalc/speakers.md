# Speakers and volume wheel

[PicoCalc](../picocalc.md) · [简体中文](../../picocalc/speakers.md) · [Online guide](https://peterpanstechland.github.io/docs/projects/2026/bk-pico/picocalc/speakers)

For the `speaker` application leave J9 open. BK P29 stays low. Remove headphones, start with the wheel low, press P and raise the level gradually.

| Path | Header | Pico | BK7258 | Output |
| --- | --- | --- | --- | --- |
| Left | 31 | GP26 | P22 | PWM2 |
| Right | 32 | GP27 | P23 | PWM3 |

The AUDIO section of the [carrier schematic](https://github.com/clockworkpi/PicoCalc/blob/master/clockwork_Mainboard_V2.0_Schematic.pdf) shows the U501 buffer, filters, SW501 dual potentiometer and two AW8010 amplifiers. The [factory firmware](https://github.com/clockworkpi/PicoCalc/blob/master/Code/picocalc_keyboard/picocalc_keyboard.ino) senses headphones on PC12 and controls the amplifiers on PA14. The wheel changes analog amplitude directly. It has no encoder count. LEVEL reflects only digital gain.

## Play a buffer

```c
#include "pc_speaker.h"

int play_mono(const int16_t *pcm, unsigned samples)
{
    _Atomic bool cancel = false;
    pc_spk_stats stats = {0};
    return pc_spk_play(pcm, samples, PC_BOTH, 2, &cancel, &stats);
}
```

Supply signed 16-bit, 16 kHz mono PCM. Count samples, up to ten seconds. Choose `PC_LEFT`, `PC_RIGHT` or `PC_BOTH`. PWM2/3 share TIM2 and CCR4 on PWM unit 0, so both speakers receive the same signal. Use one owning task and retain the buffer until return. Another task can set the cancellation flag.

- AP Timer 3 advances one sample every 1625 ticks of the 26 MHz crystal. The PWM carrier takes 650 ticks, or 40 kHz. Input words are 16 bits and the timer has 650 positions per carrier period.
- The worker stages PSRAM samples in a 2048-entry buffer. The interrupt consumes the next compare value without reconfiguring PWM for every sample.
- Use the [project GPIO map](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/usr_gpio_cfg.h). The SDK default uses P8/P9, conflicting with LCD DC and J9 data. Reserve Timer 3 and avoid concurrent `pc_beep` or ADC use on P22/P23.

## Check the tail

1. S runs the transition with zero samples. P plays one 240 ms burst per side. L and R isolate individual speakers. N/B lower and raise the next digital playback level.
2. Early tests produced an extra sound after each burst. Version 1.3 fades the last 30 ms of the probe. Each end adds 64 ms of smooth bias transition and about 36 ms of silence. Both active pads are parked low before stopping PWM. The application retains ownership of the channels.
3. The original unit passed listening checks for left, right, the wheel and the tail. Six consecutive segments had zero underruns. A 48,000-sample test took about 3.201 s including transitions. An ordinary GPIO input read counted no edges even when audio worked.

On a standalone board use `ap_cmd spk ?` for version. Substitute `s`, `p` or `t` for silence, routing or timing. Check `EMPTY` for underruns. Code 42 indicates Timer 3 contention, 44–47 flag clock or buffer problems, and 48–49 concern shutdown or the final compare value.

[Driver](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/pc_speaker.c) · [API](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/pc_speaker.h) · [Duty conversion](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/pc_pwm_duty.h) · [Tests](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/tests/test_duty.c)
