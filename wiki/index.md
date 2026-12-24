# RoboMon BK Pico 开发指南

[English](en/index.md)

**RoboMon BK Pico · A9.5 EVT R1** 把一块 BK7258 模组、双麦克风、数字功放和单节锂电电源放在 21 × 72 mm 的板上。两排通孔沿用 Pico 的位置。装进 ClockworkPi PicoCalc 后，可以直接用原装键盘和 320 × 320 屏，还能用底板的两只喇叭和音量轮。J9 供外接喇叭使用。

**[PicoCalc 驱动中心](picocalc.md)**　[快速构建](picocalc/start.md) · [屏幕](picocalc/display.md) · [键盘](picocalc/keyboard.md) · [电量](picocalc/battery.md) · [内置喇叭](picocalc/speakers.md) · [双麦](picocalc/microphones.md)

![小智离线待机](../assets/idle.png) ![小智字幕样例](../assets/subtitle-demo.png)

两张图都由 LCD1 的绘制代码在电脑上生成。电量、音量和字幕是演示值。首件确认了待机画面和 V、B 键调音量，联网字幕还需实测。

## 先选一条路线

| 手边有什么 | 从哪里开始 | 验收信号 |
| --- | --- | --- |
| 一块刚焊好的板 | [断电检查和单板上电](hardware.md) → [引脚图](pinout.md) | VSYS 有电，3V3 正常，有启动日志 |
| 电脑，还没拿到板 | [源码、SDK 与主机测试](build.md) | 引脚、总线、电量计和 14 个界面状态测试通过 |
| 一套原厂 PicoCalc | [底板自检](picocalc.md) → [无线和音频](wireless.md) | 彩条、键码、BAT 和底板左右喇叭 |
| 想做语音终端 | [小智 LCD1](xiaozhi.md) → [验证和排障](validation.md) | 先做离线录放，再接自己的服务测试打断 |

## 如何选择应用

**内置喇叭示例**使用 `ap_cmd spk`。按 P 试音、V 双麦回听，滚轮实时调音量。`board` 和小智继续使用各自的音频路径。

**板级自检**用 `ap_cmd robo`。它提供 PicoCalc 外设测试、Wi-Fi、BLE 状态服务和经典蓝牙音箱。**小智 LCD1** 用 `ap_cmd xz`，复用总线和音频驱动，应用核关闭蓝牙，增加中文界面、双麦采集和语音会话。各应用独立构建。切换前先保留能恢复的备份。

首次上电只用一处供电。安装前核对 USB-C 朝向、排针高度、天线净空和板尾长度。相同孔距不能保证适配原 Pico 外壳、所有电气功能或固件。

## 资料入口

[源码仓库](https://github.com/peterpanstechland/RoboMon-BK-Pico) · [40 针 CSV](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/hardware/Pinout.csv) · [测试点 CSV](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/hardware/TestPoints.csv) · [模组焊盘表](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/Module.csv)

这份记录覆盖一块工程样机。电池充放电、安全和温升、量产一致性、带壳声学与在线对话仍需验证。公开范围包括自研程序及对照表，第三方 SDK 需单独取得。自研代码按 [MIT](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/LICENSE) 发布，字体见 [OFL](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/xiaozhi_bk7258/FONT-LICENSE.txt)。

## 章节目录

- [01 · 首次上电和硬件](hardware.md) · 沿电源路径定位测点，区分板载电池、底板供电与喇叭输出。
- [02 · 40 针和 11 个测试点](pinout.md) · 核对物理脚号、Pico 标记和 BK GPIO，按探测面查找测试点。
- [03 · 构建、下载与恢复](build.md) · 固定 SDK 版本，运行主机测试，区分完整包与应用分区，并验证读回。
- [04 · PicoCalc](picocalc.md) · 用彩条与按键事件检验 SPI 和 I²C，排查背光、存储与滚轮。
- [05 · 板载音频、蓝牙和 Wi-Fi](wireless.md) · 从一声测试音到手机音乐，读取 BLE 状态并逐步验证网络。
- [06 · 小智 LCD1 和双麦打断](xiaozhi.md) · 离线测试录放，理解字幕、回声消除、语音门限与局域网协议。
- [07 · 实测记录和排障](validation.md) · 首件的供电故障、显示性能、音频时钟与复测清单。
