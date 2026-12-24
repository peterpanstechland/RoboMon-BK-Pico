# RoboMon BK Pico

**BK7258 · PicoCalc · A9.5 EVT R1**

[中文 Wiki](wiki/index.md) · [English Wiki](wiki/en/index.md) · [博客开发记录](https://peterpanstechland.github.io/zh-Hans/blog/robomon-bk-pico) · [Online guide](https://peterpanstechland.github.io/docs/projects/2026/bk-pico)

一块用 Pico 排针连接原厂 ClockworkPi PicoCalc 的双麦语音开发板。原装键盘、320 × 320 屏、J9 喇叭和板上 USB-C 串口分开调试。板长 72 mm，先核对机械空间和电源方向。

![LCD1 idle preview](assets/idle.png) ![LCD1 caption preview](assets/subtitle-demo.png)

LCD1 主机渲染预览，数值与字幕为样例。首件已确认屏幕、按键和 J9 声音。在线语音与装壳后的打断效果仍需实测。

## PicoCalc

[驱动目录](firmware/picocalc_bk7258/) · [中文指南](wiki/picocalc.md) · [English guide](wiki/en/picocalc.md) · [在线文档](https://peterpanstechland.github.io/zh-Hans/docs/projects/2026/bk-pico/picocalc)

原厂底板可直接使用内置喇叭和音量轮。选择 [speaker 示例](firmware/picocalc_bk7258/examples/speaker/speaker_demo.c)，按 P 试左右、V 回听双麦。默认 board 自检应用另有屏幕、按键、背光、两套电池状态、存储、串口和无线测试。

## 从这里开始 · Start here

- [01 · 首次上电和硬件](wiki/hardware.md) · [Hardware and first power](wiki/en/hardware.md)
- [02 · 40 针和 11 个测试点](wiki/pinout.md) · [40 pins and 11 test points](wiki/en/pinout.md)
- [03 · 构建、下载与恢复](wiki/build.md) · [Build, flash and recover](wiki/en/build.md)
- [04 · PicoCalc](wiki/picocalc.md) · [PicoCalc drivers](wiki/en/picocalc.md)
- [05 · 板载音频、蓝牙和 Wi-Fi](wiki/wireless.md) · [Audio, Bluetooth and Wi-Fi](wiki/en/wireless.md)
- [06 · 小智 LCD1 和双麦打断](wiki/xiaozhi.md) · [XiaoZhi LCD1 and barge-in](wiki/en/xiaozhi.md)
- [07 · 实测记录和排障](wiki/validation.md) · [Bench notes and troubleshooting](wiki/en/validation.md)

## 源码和数据 · Source and data

- [DOOM R3.3 · PicoCalc 移植源码与复测步骤](firmware/doom_bk7258/) · [实测摘要](firmware/doom_bk7258/bench.txt) · 自备引擎和游戏数据

- [板级驱动及自检](firmware/picocalc_bk7258/ap) · [小智客户端](firmware/xiaozhi_bk7258)
- [排针](hardware/Pinout.csv) · [探针坐标](hardware/TestPoints.csv) · [模组焊盘](firmware/picocalc_bk7258/Module.csv)
- [本机测试](firmware/picocalc_bk7258/verify.py) · [小智测试](firmware/xiaozhi_bk7258/verify.py)

先用 Python 3.11 和主机 GCC 在仓库根目录检查板级驱动，无需接板。

~~~sh
python -X utf8 firmware/picocalc_bk7258/verify.py
~~~

![USB-C up, physical and BK pins](assets/pinout.svg)

## Scope and license

Hardware bring-up on one engineering sample. Power the board from a single source and leave J11 empty during first tests. Use the [build guide](wiki/en/build.md) for SDK setup and verification limits. The DOOM port is source-only. No third-party engine, game data, firmware images, vendor SDK or private CAD projects are bundled.

自研板级驱动、小智客户端与配套软件文档采用 [MIT](LICENSE)。硬件设计和第三方依赖沿用各自许可。

[MIT](LICENSE) covers our original software and its documentation. Hardware designs and external dependencies retain their respective terms. [Noto Sans SC font notice](firmware/xiaozhi_bk7258/FONT-LICENSE.txt).
