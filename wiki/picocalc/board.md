# 板载外设与无线

[PicoCalc](../picocalc.md) · [English](../en/picocalc/board.md) · [在线阅读](https://peterpanstechland.github.io/zh-Hans/docs/projects/2026/bk-pico/picocalc/board)

本页使用 `board` 自检应用。无线和 J9 使用 BK 板自己的硬件。`speaker` 示例只注册 `spk` 命令，把 J9 功放关闭。小智 PC2 也用底板内置喇叭。以下自检版 A2DP 走 J9。[PC2.1 的 F5 音箱模式](../xiaozhi.md)使用底板内置喇叭。

## Board 2.5 · 用 F8 排查输入和输出

按 F8 进入自检页。从低音量开始，J9 使用外接喇叭。只想在小智上回听双麦时，直接按 F2，无需切换固件。

| 按键 | 串口命令 | 检查内容 |
| --- | --- | --- |
| H | `ap_cmd robo health` | LCD、键盘、电量、PSRAM、SD 和外部 RAM |
| E | `ap_cmd robo levels` | 功放关闭，测 3 秒两路 RMS 和峰值 |
| Z | `ap_cmd robo zero` | J9 功放开启，送数字零，对比底噪 |
| K | `ap_cmd robo probe` | 两次短音与前后背景对比 |
| 1 / 2 | `ap_cmd robo mic1` / `ap_cmd robo mic2` | 分别录 3 秒，回放指定通道 |
| R / Esc | `ap_cmd robo record` / `ap_cmd robo stop` | 自动选择一路回听或取消 |

[采集与统计](../../firmware/picocalc_bk7258/ap/diagnostic.c) · [串口自动测试](../../firmware/picocalc_bk7258/tests/bench_audio.py) · [两麦近讲对照](../../firmware/picocalc_bk7258/tests/mic_pair.py)

首件更换 MK1、MK2 后，两段回放均能辨认人声。历史统计保留了换麦前的异常和当时的增益。不要用通道号直接推断声孔位置。

[自检手册](../../firmware/picocalc_bk7258/SDK.md) · [双麦测点图](../../firmware/picocalc_bk7258/MIC-Map.png) · [首件记录](../../firmware/picocalc_bk7258/BENCH.md)

## 其他测试

| 功能 | 操作 | 实现 |
| --- | --- | --- |
| 板载状态与 LED3 | `ap_cmd robo status`、`ap_cmd robo led`，P37 | [board.c](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/board.c) |
| 双麦电平 | `ap_cmd robo mic`，先看声音变化 | [audio.c](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/audio.c) |
| J9 数字功放 | 音量先低，`ap_cmd robo vol 4`、`ap_cmd robo tone` | [I²S 输出](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/audio.c) |
| Wi-Fi | F9 扫描、选中热点，确认拿到 IP | [radio.c](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/radio.c) |
| BLE | F10 切换广播，连接 RoboMon Pico 读状态 | [ble.c](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/ble.c) |
| 经典蓝牙音箱 | F8 → A，连接 RoboMon Audio，再从手机试听 | [speaker.c](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/speaker.c) |

## 分清两套喇叭

J9 使用 P6 BCLK、P7 LRCK、P9 DOUT 和 P29 功放控制，P8 留给 LCD。只有接外部喇叭才用此路径。底板音量轮只影响 GP26/GP27，无法调整 J9。代码中 `speaker.c` 管蓝牙音箱，`pc_speaker.c` 管底板 PWM。

## 验证顺序

先看 LED 和供电状态，再单独确认音频、BLE 和 Wi-Fi。最后测试并发。看到热点表示扫描工作，连接上且获得 IP 才通过联网检查。BLE 控制为近场调试接口，测试后关闭。不要把真实网络凭据放进源码或日志。

[无线命令与状态包](../wireless.md) · [小智客户端](../xiaozhi.md) · [整板测试记录](../validation.md)
