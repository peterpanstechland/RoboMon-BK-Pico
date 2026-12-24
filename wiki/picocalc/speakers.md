# 内置喇叭与音量轮

[PicoCalc](../picocalc.md) · [English](../en/picocalc/speakers.md) · [在线阅读](https://peterpanstechland.github.io/zh-Hans/docs/projects/2026/bk-pico/picocalc/speakers)

用 `speaker` 示例时，J9 留空，BK 板的 P29 保持低电平。底板两只喇叭直接播放。先拔耳机，把左侧滚轮调低，按 P，再慢慢调大。

| 路径 | 物理脚 | Pico | BK7258 | 输出 |
| --- | --- | --- | --- | --- |
| 左 | 31 | GP26 | P22 | PWM2 |
| 右 | 32 | GP27 | P23 | PWM3 |

[原厂电路图](https://github.com/clockworkpi/PicoCalc/blob/master/clockwork_Mainboard_V2.0_Schematic.pdf) 的 AUDIO 区依次有 U501 缓冲、滤波网络、SW501 双联电位器和两颗 AW8010。[底板固件](https://github.com/clockworkpi/PicoCalc/blob/master/Code/picocalc_keyboard/picocalc_keyboard.ino) 通过 PC12 检测耳机、PA14 控制功放。滚轮直接调模拟幅度，没有可读取的编码器计数，屏幕 LEVEL 仅表示数字音量。

## 调用播放接口

```c
#include "pc_speaker.h"

int play_mono(const int16_t *pcm, unsigned samples)
{
    _Atomic bool cancel = false;
    pc_spk_stats stats = {0};
    return pc_spk_play(pcm, samples, PC_BOTH, 2, &cancel, &stats);
}
```

`pc_spk_play` 接受有符号 16 位、16 kHz 单声道 PCM，长度是样本数，最多 10 秒。支持 `PC_LEFT`、`PC_RIGHT`、`PC_BOTH`。两路共享 PWM0 单元的 TIM2 和 CCR4，双侧播放相同的单声道信号。单个任务独占，缓冲区在函数返回前保持有效。另一任务可以将取消标志置真。

- AP Timer 3 每 1625 个 26 MHz 时钟更新一个样本。载波周期 650 拍，即 40 kHz。16 位是输入格式，PWM 每周期有 650 个计数位置。
- 工作线程从 PSRAM 取数据放入 2048 项缓冲区。中断只取下个比较值，避免逐样本重配外设。
- 使用[项目引脚表](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/usr_gpio_cfg.h)。SDK 默认 PWM2/3 位置会占用 P8/P9，分别影响显示 DC 和 J9 的数据线。不要同时使用 `pc_beep`、P22/P23 ADC 或第二个 Timer 3 使用者。

## 检查尾音

1. `S` 只走零样本和启停流程。`P` 应当左、右各一次，每段正文 240 ms。`L` 或 `R` 可单测。`N/B` 调低或调高下次播放的数字电平。
2. 早期版本在每段结束后多响一下。1.3 在试音末尾 30 ms 淡出，每端留 64 ms 平滑偏置过渡和约 36 ms 静音，结束时先把引脚拉低，再停 PWM。保留 PWM2/3 占用直到应用结束。
3. 参考实板上，左右试音、滚轮和收尾均已确认。连续六段测试无缓冲欠载，48,000 样本加两端过渡约 3.201 秒。GPIO 普通输入回读曾计不到边沿，不能仅据此判定无输出。

单板 USB 调试可用 `ap_cmd spk ?` 查版本，把问号替换成 `s`、`p`、`t` 分别执行静音、左右及长时序检查。`EMPTY` 是欠载次数。返回 42 先查 Timer 3 占用，44–47 查时钟和缓冲，48–49 查停机电平与最后的比较值。

[驱动](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/pc_speaker.c) · [接口](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/pc_speaker.h) · [占空比](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/pc_pwm_duty.h) · [测试](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/tests/test_duty.c)
