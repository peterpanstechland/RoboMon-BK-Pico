# 05 · 板载音频、蓝牙和 Wi-Fi

[目录](index.md) · [上一章](picocalc.md) · [下一章](xiaozhi.md) · [English](en/wireless.md)

以下命令适用于 board 自检版。需要手机通过 PicoCalc 内置喇叭播放时，请用[小智 PC2.1 的 F5 音箱模式](xiaozhi.md)。这两个应用的设备名相同，音频出口不同。

**Board 2.5 · Audio R2**　[自检手册](../firmware/picocalc_bk7258/SDK.md) · [双麦测点图](../firmware/picocalc_bk7258/MIC-Map.png) · [首件记录](../firmware/picocalc_bk7258/BENCH.md)

按 F8 后，E 测双麦电平，Z 送数字零，K 对比两声短音，1 和 2 分路回听。详见[按键与串口命令](picocalc/board.md)。

## 先让 J9 发声

用板级自检程序，串口 115200 8N1，无流控，每次发送一行。断电将同一只喇叭的两根线分别接 **J9.1 SPK_LOAD_P** 和 **J9.2 SPK_LOAD_N**。可从 8 Ω、1 W 候选单元和低音量开始验证。两端都是桥接输出，任何一端都不能接地或接普通示波器地夹。需要测差分输出时使用合适的差分探头。

~~~text
ap_cmd robo status
ap_cmd robo led
ap_cmd robo mic
ap_cmd robo vol 4
ap_cmd robo tone
~~~

观察 LED3，分别朝两个声孔说话，比较两路峰峰值。接着听两声 1 kHz、每声约 240 ms 的测试音。等价按键为 F8 后的 L、M、T。若提示 AUDIO BUSY，先检查音箱状态并关闭音箱模式。F3/F4 的声音走底板。

[音频驱动](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/audio.c) 只映射 I²S 发送，P6 位时钟，P7 帧同步，P9 数据，P29 控制 NS4168。U8 和双麦共用 3V3，电源没有电气隔离。大音量伴随重启或噪声时，先降音量，分别在静音、播放和无线发射时观察 TP2 电压及瞬态。尚未实测最坏情况下的电流余量。

## 经典蓝牙音箱

1. 查询 `ap_cmd robo status`。若 `A:OFF`，发送 `ap_cmd robo audio` 或在 F8 页按 A。两分钟内在手机选 **RoboMon Audio**。
2. 播放一段本地声音。Board 2.5 的 J9 音量默认 6，范围 0–25，重启还原。先把手机媒体音量调低，再慢慢调高。
3. 再看状态。`PAIR → LINK → PLAY` 对应配对、已连、播放。包数不动时查手机输出路由，包数增加而解码帧不增时查 SBC，帧在增就看丢帧和 PEAK。PEAK 表示上一次查询以来软件送往 I²S 的采样绝对值峰值。最后检查功放和喇叭。
4. [接收端](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/speaker.c) 把左右声道混成单声道。配对信息只在内存中留一个对端。重启后如无法重连，可先在手机忽略旧设备。再发一次音箱命令可关闭。

## BLE 状态和控制

按 F10 或发 `ap_cmd robo ble` 开关 **RoboMon Pico**。这是无鉴权的近场测试服务，只在需要时开启。服务 UUID 为 `72580001-e153-4bb2-af13-526f626f4d6e`。把前八位换成 `72580002` 读 12 字节状态，换成 `72580003` 写单字节 `00` 关灯或 `01` 开灯。

| 字节 | 解释 |
| --- | --- |
| 0–1 | 协议版本 1、LED 开关 |
| 2 | Wi-Fi 状态 0 关闭，1 连接中，2 已获 IP，3 失败 |
| 3 | 音箱状态 0 关闭，1 可配对，2 已连，3 播放，4 异常 |
| 4 | 低两位为充电状态，位 2 为告警，位 3/4/5 为通信失败、等待、样本无效 |
| 5 | 电量数据有效标志，先检查它 |
| 6–9 | 两个小端 16 位数，电压单位 mV，电量单位 0.01% |
| 10–11 | 主次版本号 9、5 |

有蓝牙适配器的电脑安装 `bleak`，运行 `python firmware/picocalc_bk7258/tests/ble_check.py`。脚本会读状态、切换 LED 并尝试恢复原值。只在自己的测试板附近使用。

## Wi-Fi 拿到 IP 才算连上

F9 扫描，界面保留最强的 12 个不同网络名。上下选择，回车、输入测试口令、再回车。Esc 取消，列表页 D 断开。单板可按顺序使用 `ap_cmd robo scan`、`ap_cmd robo join SSID PASSWORD`、`ap_cmd robo status` 和 `ap_cmd robo leave`。只用临时 2.4 GHz 网络，关闭串口日志，替换占位符。终端可能回显口令。

首件曾扫到 42 个热点，蓝牙音乐和 BLE 可同时工作。复测 Wi-Fi 时单独记录 `W:UP`、路由器租约和重连结果。扫描数量不能证明已取得 IP 或已接通语音服务。
