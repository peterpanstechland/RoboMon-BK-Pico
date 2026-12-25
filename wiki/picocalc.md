# 04 · PicoCalc

[目录](index.md) · [上一章](build.md) · [下一章](wireless.md) · [English](en/picocalc.md)

**RoboMon BK Pico A9.5 EVT R1 × ClockworkPi PicoCalc V2.0**

[Board 2.5 自检](picocalc/board.md) · [双麦测点图](../firmware/picocalc_bk7258/MIC-Map.png) · [SDK 手册](../firmware/picocalc_bk7258/SDK.md) · [换麦前后记录](../firmware/picocalc_bk7258/BENCH.md)

只想让整机发声？从 [构建内置喇叭示例](picocalc/start.md) 开始。屏幕出现 `SPK 1.3` 后，按 S 检查静音，P 试左右，V 回听两路麦克风。**无需外接 J9**。如果要读 BAT、测 SD 或无线，使用默认 `board` 自检程序。安装和拆卸前先断电。

[驱动源码](https://github.com/peterpanstechland/RoboMon-BK-Pico/tree/main/firmware/picocalc_bk7258) · [内置喇叭示例](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/examples/speaker/speaker_demo.c) · [40 针引脚表](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/hardware/Pinout.csv)

## 按外设查找

| 任务 | 入口或验收信号 |
| --- | --- |
| [构建与首次上电](picocalc/start.md) | `board` / `speaker` · SDK 3.1.1.9 |
| [屏幕与 SPI](picocalc/display.md) | 320 × 320 · RGB565 → RGB666 |
| [键盘与背光](picocalc/keyboard.md) | `0x1F` · BIOS / DOWN / HOLD / UP |
| [底板电量与 BK 电量计](picocalc/battery.md) | BAT · CW2015 · BQ25185 |
| [内置喇叭与音量轮](picocalc/speakers.md) | GP26 / GP27 · 16 kHz PCM · 40 kHz PWM |
| [双麦采集与回放](picocalc/microphones.md) | V · PLAY 1 / PLAY 2 · G VOICE |
| [microSD、外部 RAM 与串口](picocalc/storage.md) | F5 · F6 · F7 |
| [板载外设与无线](picocalc/board.md) | LED · J9 · BLE · A2DP · Wi-Fi |

**验证范围**　首件确认屏幕显示、按键、电池读数、左右发声、滚轮和双麦回听。SPK 1.3 的试音尾声已修正，默认 G VOICE 2/3 清楚够响。公开版分离了驱动和界面，主机测试与 SDK 双核构建通过，未重新刷板做声学测试。下方 F 键仅适用于 `board` 自检程序。

## 断电安装

适配对象是 [ClockworkPi PicoCalc 原厂底板](https://github.com/clockworkpi/PicoCalc/blob/master/clockwork_Mainboard_V2.0_Schematic.pdf) 和原装键盘固件。无需给 STM32 刷机。先在单板上准备好自检应用。

取下原 Pico，检查两端定位。1 对 GP0，40 对 VBUS，39 对 VSYS，38 对 GND。确认天线、后座和背面元件不顶住外壳。第一次用底板供电时，断开 BK 的 USB-C 并保持 J11 空置。底板 J301.2 会到 39 脚。D1 位于 BK 充电器与 VSYS 之间，底板和 VSYS 仍然直连。不要并联试电。需要观察日志时参见[只收不发的接法](pinout.md)。

## 上电后按顺序试

| 自检应用操作 | 预期 | 异常时先查 |
| --- | --- | --- |
| 观察彩条 | 红、黄、绿、青、蓝、紫、白、黑铺满屏幕 | 全黑查背光和复位，全白查命令、DC 和片选，错色查像素格式 |
| 按一下再长按字符键 | DOWN、HOLD、UP 和十六进制键码 | 读不到 BIOS 先查 P35/P36，再看时序 |
| F1、F2 | 分别切屏幕和键盘背光 | 核对亮度回读和肉眼变化 |
| F3、F4 | 底板左 660 Hz、右 880 Hz，各 85 ms | 查滚轮、耳机检测和底板功放。首次测试不要佩戴耳机 |
| F5 | 初始化 SD 并读 LBA 0 校验 CRC16 | 先看插卡检测 P34，再查 SPI。此项不写卡 |
| F6 | 读外置 RAM 的 `0x9F` ID，第二字节期望 `0x5D` | 软件 SPI 时序可能影响识别。此项不验证读写容量 |
| F7 | UART2 在底板默认路由发一行测试字，115200 8N1 | 检查 GP0/1。下载走另一条 UART0 |
| F8 → P | 预热后送 12 帧合成图，Esc 返回 | 按相同无线状态重复测量 |
| F8、F9、F10 | 板载测试、无线列表、BLE 开关 | 详见[音频和无线](wireless.md) |

## 屏幕的三个关键细节

1. [总线代码](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/bk_port.c) 配 SPI1 模式 0，目标 8 MHz。SCK/MOSI/MISO/CS 为 P2/P4/P5/P3，DC 为 P8，复位为 P25。屏幕写入成功只表明传输完成，最后还得看实物。
2. [初始化序列](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/picocalc.c) 依次复位高 20 ms、低 30 ms、高 150 ms。`0x3A=0x66`，`0x36=0x48`。退出休眠和开屏各留 125 ms。软件 RGB565 转成线上 RGB666，每像素发三字节。
3. LCD1 独立任务对比两帧。首帧全刷，之后每 8 行合并左右变化区间，用 DMA 发送。SPI 走晶振时钟，避免调整音频 PLL。屏幕静止时 `FRAMES` 可以不变。

## 键盘和滚轮

STM32 从地址 `0x1F`，由 P35/P36 软件开漏 I²C 驱动。写寄存器后 **STOP，等待 16 ms，再单独读两字节**。`0x01` 读 BIOS，`0x09` 读状态与键码，状态 0/1/2/3 对应空闲、按下、按住、释放。`0x0B` 读底板电量，第二字节低 7 位为百分比，最高位为充电标志。背光写命令为 `0x85` 和 `0x8A`。异常应答丢弃，避免误按。

左侧 SW501 是双联模拟电位器，位于底板 GP26/27 的声音路径。原线束没有提供 A/B 相计数，也没有经键盘接口上报位置。小智 PC2 的 V/B 控制底板数字音量。自检的 F8 页用 V/B 调 J9 音量。
