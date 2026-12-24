# 06 · 小智 LCD1 和双麦打断

[目录](index.md) · [上一章](wireless.md) · [下一章](validation.md) · [English](en/xiaozhi.md)

## 第一轮只做离线测试

等串口出现 `BK Pico / xz ready` 和 `LCD 320x320 FIRST FRAME`。第一块样机约 1.46 秒显示首帧。看到「离线待机」后试 V、B，右下角数字应变化。再按 F3 试听 J9。按键定义见 [display.h](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/xiaozhi_bk7258/display.h)。

| 按键 | 动作 |
| --- | --- |
| V / B | J9 数字音量减 / 加，开机 8，范围 0–25 |
| ↑ / ↓ | 屏幕背光增 / 减 |
| F2 | 未连接服务时录 3 秒并在本地回放，再按取消 |
| F3 | 空闲时两声试音 |
| F9 | 未在对话中：打开热点配网。热点名是 `Xiaozhi-` 加 MAC 末两字节，手机浏览器访问 http://192.168.4.1 |
| F1 | 服务就绪时开始。本机没有本地唤醒词。播报结束后自动继续听，聆听时 F1 结束上行 |
| Esc | 取消当前轮次和本地录放 |

单板没有键盘也可用串口，逐条发送，等前一个动作结束再继续。

~~~text
ap_cmd xz lcd
ap_cmd xz vol 8
ap_cmd xz tone
ap_cmd xz mic
ap_cmd xz check
~~~

`lcd` 看 ERR、BIOS、KEYS、VOL 和 FRAMES。`mic` 比较双通道峰峰值。`check` 出现 SAY A SENTENCE 后说三秒话。第一遍回放保持安静，第二遍在回放中间插话。观察 `LOCAL / CUT`，时间从回放开始算。本地样本仅存 RAM。听不到时先回到[功放分段检查](wireless.md)。

## 双麦是怎样打断播报的

两颗顶进声麦克风中心相距约 41.5 mm。[capture.c](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/xiaozhi_bk7258/capture.c) 在初始化 VAD 前调用 `bk_audio_osi_funcs_init` 注册回调，采集双路 16 kHz PCM，每 20 ms 每通道 320 点。AEC v3 参考取上一帧送入 J9 的缩放单声道数据，尚未按 DMA 播放位置校准。`dist=2` 是当前 SDK 参数，不能当作实测物理距离。

1. [门限代码](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/xiaozhi_bk7258/gate.h) 在播报最初 8 帧抑制误触发，共 160 ms。
2. 此后同时要求语音活动检测为真、消回声后平均绝对幅度达到 180。连续 4 帧，即 80 ms，才触发。中间有一帧不够就重新计数。
3. [会话状态机](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/xiaozhi_bk7258/voice.c) 先静音，发送 `abort`、新一轮 `listen`（`mode` 为 `auto`），再补发最近 180 ms，减少吃掉开头音节。正常播完后自动回到聆听。

保持喇叭位置和音量固定，安静回放与中途插话各做 10 次。记录误切、漏切和 CUT 时间。先用 `ap_cmd xz delay 16` 调附加延迟，16 点约 1 ms，再用 `ap_cmd xz gate 180` 调门限。重启还原。`MAX AVG` 是最大帧平均绝对幅度，不能换算为回声衰减量。装壳后按同样的距离和音量复测。

## 再接自己的测试服务

配网、激活和会话按小智开源方案。没有已保存的 Wi-Fi，或保存的网络约 60 秒仍连不上时，板子打开开放热点 `Xiaozhi-XXXX`（XXXX 为 MAC 末两字节）。地址是 http://192.168.4.1 ，DNS 把查询指到这台板子。手机提交网络名、密码，高级选项可改 OTA 地址；留空则用 `https://api.tenclass.net/xiaozhi/ota/`。

连上后向该地址 POST 版本 2 的设备信息，带头 `Device-Id`、`Client-Id`（本机保存的 UUID）、`Activation-Version: 1`。应答里的激活码显示在屏幕上，并继续 POST `{OTA}/activate`，直到返回 200。会话使用应答里的 WebSocket 地址和令牌，握手带 `Authorization`、`Protocol-Version`、`Device-Id`、`Client-Id`。hello 声明设备侧 AEC。聆听模式是 `auto`。应答里的 MQTT 字段完整时走 MQTT 3.1.1，语音是 UDP 上的 AES-CTR Opus；否则走 WebSocket。固件 URL 不下载，本机镜像不是 ESP 应用。没有本地唤醒词，第一轮按 F1。F4 可调音量和打断（宽松 / 标准 / 严格）。

~~~text
ap_cmd xz config
ap_cmd xz talk
ap_cmd xz stop
~~~

`config` 重新打开热点。收到 `READY` 再发 `talk`。说完后可主动 `stop`，也可在检测到语音后静音约 700 ms 自动结束，上行最长 15 秒。断线后用同一 OTA 结果重连。

上行单声道 Opus，16 kHz，每包 60 ms。下行每条二进制消息含一包 Opus。服务端若给出 24 kHz，先解码再线性重采样到 16 kHz。`stt` 和 `tts/sentence_start` 分页显示。字库以简体中文和基础拉丁为主，缺字显示问号。主机已模拟字幕、停止与打断顺序。在线识别率、实际延时和带壳打断仍需实测。口令只写入本机 EasyFlash。
