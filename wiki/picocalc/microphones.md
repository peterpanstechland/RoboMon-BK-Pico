# 双麦采集与回放

[PicoCalc](../picocalc.md) · [English](../en/picocalc/microphones.md) · [在线阅读](https://peterpanstechland.github.io/zh-Hans/docs/projects/2026/bk-pico/picocalc/microphones)

在 `speaker` 应用中按 V。倒数 3 秒后看到 `TALK / 3 S` 再说话。`PLAY 1` 和 `PLAY 2` 按 ADC 通道顺序回放，每次两只喇叭同时发声。输入通道号和左右喇叭互相独立。要判断某一颗麦克风的位置，用固定声源分别靠近两个声孔做对照。

## 采集接口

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

- `pc_mic_record` 使用双通道差分 ADC、16 kHz、16 位 PCM。DMA 每帧收 320 对样本，先用 10 帧建立直流估计，再保留 150 帧。应用在 PSRAM 分配 192,000 字节，前 48,000 个样本放通道 1，后面放通道 2。
- 可选的 `on_ready` 回调在预热后运行，应在一帧内返回。遇到取消、超时或缓冲溢出就丢弃整段。先停止采集再播放，回放后清除缓存。串口命令没有录音入口。
- `CH1 / CH2` 是输入 RMS，`OUT` 是处理后、数字音量与模拟滚轮之前的 RMS。它们是 PCM 数值，不能当成声压级。

## 试音响，人声轻

一次实测的输入为 222 / 208。两路电平接近，旧算法却可能把持续说话当作底噪。按 G 循环切换，下一次 V 生效。每次 V 都会重新录音。

| 人声档 | 处理 | 适合 |
| --- | --- | --- |
| 1 | 整段固定增益 | 与 1.1 版本对比 |
| 2，默认 | 降低低频、增强清晰度，按约 100 ms 局部电平平滑调节增益 | 实板确认清楚且够响 |
| 3 | 提高活动语音目标，保留软限幅 | 说话距离较远时尝试 |

如果两路都很小，先按 P 区分采集和播放。若只有一路不随说话变化，检查声孔和焊接，再检查麦克风偏置和信号。原型换掉两颗麦克风后两路都恢复，但这一次返修无法区分器件和焊接原因。

[采集](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/pc_mic.c) · [增益与限幅](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/pc_voice_gain.h) · [示例](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/examples/speaker/speaker_demo.c) · [测试](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/tests/test_voice.c)
