# 小智 PC2 · RoboMon BK Pico × PicoCalc

[中文使用指南](../../wiki/xiaozhi.md) · [English guide](../../wiki/en/xiaozhi.md) · [Build](../../wiki/en/build.md) · [Board pinout](../../hardware/Pinout.csv)

使用 A9.5 EVT R1 的两颗模拟麦克风和原厂 PicoCalc V2.0 的左右喇叭。J9 功放关闭。与 `board` 和 `speaker` 两个独立示例分开构建。离线按 F3 依次检查左、右和双侧同响，F2 回听两个麦克风通道。F4 设置，F9 配网，服务就绪后 F1 对话。

## TURN 21 · 蓝牙长播放

[音频重采样](bt_pcm.h)按 PWM 积压量微调转换比。[蓝牙接收](../picocalc_bk7258/ap/speaker.c)使用预分配缓冲区，在回调和解码任务之间传递指针。F5 音箱模式下发送 `ap_cmd xz bt` 可同时检查复位码、排队采样数、缓冲区峰值和分类丢弃计数。[排查步骤与字段说明](../../wiki/xiaozhi.md#turn-21--排查长时间播放后断联)。

## TURN 20 · 蓝牙唱机

按 **F5** 进入，手机选择 **RoboMon Audio**。青色唱标显示配对倒计时，紫色表示已连接、等待播放。收到连续音频帧后，唱针落下，唱标变成金色。按 **F8** 在唱机与音频详情间切换，**F5 / Esc** 返回小智。

![配对、连接与播放](../../assets/xz-turn20-deck.png)

[八段频谱](bt_bands.h)分析已提交到喇叭队列的单声道 PCM，只向[屏幕任务](bt_draw.h)发布一个 32 位电平值。两侧柱形镜像显示同一组数据。原有调音、配对、F6 口令学习和 F7 清除逻辑保持不变。

## TURN 19 · 表情界面

[查看 320 × 320 界面预览](../../assets/xz-turn19-faces.png)。聆听时两侧声条分别跟随两颗麦克风，回答时跟随解码音频峰值。头像根据小智返回的表情标记切换，重新聆听时复位。语音打断与扬声器增益沿用 TURN 18。

接入其他服务端时，可在同一会话的回答开始前或播报过程中发送 `{"type":"llm","emotion":"happy"}`。参见[小智 WebSocket 消息说明](https://github.com/78/xiaozhi-esp32/blob/main/docs/websocket.md)和[标签表](emotion.h)。对照串口的 `FACE RX`、`FACE LCD` 编号即可排查收包和显示。

## TURN 18 · 播放响度与双麦打断

先把模拟滚轮调低。V / B 在 0–12 档保持原有音量曲线，13–25 档为较轻的语音和蓝牙音频增加增益。21–25 档进一步增强小智回答的[语音清晰度与响度](reply_lift.h)。若声音过于紧凑，调到 20 档即可退出这一级处理。F2 的回听增强独立于麦克风采集。TURN 18 在 F4 的标准档支持[双麦播报打断](../../wiki/xiaozhi.md#双麦播报打断)。先估计两路回声，再用两颗麦克风同时确认插话。13–25 档的标准、灵敏模式会在疑似插话时短暂压低喇叭，复核双麦信号。检测到更早的字头时，把回看窗口从 600 ms 延长到最多 1.5 秒。[播放处理](playback_gain.h) · [主机测试](test_playback.c) · [调节与实测方法](../../wiki/xiaozhi.md#调整播放响度) · [English](../../wiki/en/xiaozhi.md#adjust-playback-level)

## PC2.1 · F4 学习唤醒词

从主页按 **F4 → ↑ → ↑ → Enter → Enter**。按照两次提示各说一遍同一个短语。显示「已学会」后按 **Esc → F4**。看到「本地唤醒监听中」再说唤醒词，等「正在聆听」再问问题。可在原页面关闭、重学或删除。[操作与隐私](../../wiki/xiaozhi.md#f4-学习唤醒词) · [English guide](../../wiki/en/xiaozhi.md#f4-custom-wake-phrase)

[待机检测](standby.h)只在联网就绪的主页启用，默认关闭。学习与匹配共用本地采集和特征提取。命中后释放采集并调用 F1 的对话流程，唤醒音频不会拼进上行。原始录音只在内存里处理。[待机特征与开关](call_profile.h)使用独立的 EasyFlash 记录 `xz_call_v1`。串口 `ap_cmd xz call` 可检查是否录入、启用、监听、学习及累计命中次数。

## PC2.1 · F5 蓝牙音箱

带 --bt 构建的扩展版在小智聆听时说“进入蓝牙音箱”或按 F5 即可切换。手机选择 RoboMon Audio。音箱模式暂停小智和 Wi-Fi，退出后尝试恢复先前的网络连接。与经典蓝牙音箱自检使用不同输出，PC2.1 走 PicoCalc 的 P22/P23。

在音箱页暂停手机播放，按 **F6**，看「请说」提示分别说两次“返回小智”。学好后，音箱页显示「本地监听」时说这句即可返回待机。按 **F5 / Esc** 随时退出。按 **F7** 后再按一次确认清除。未学习时默认关麦。[操作与隐私说明](../../wiki/xiaozhi.md#离线口令返回小智)。

[特征提取与匹配](wake_match.h)处理 16 kHz、20 ms 的音频帧。静音时使用普通聆听的本地选麦，蓝牙播放时使用双麦回声消除。程序把每次口令压缩成 32 × 12 个有符号字节，用带宽受限的动态时间规整比较两份样本。[音箱返回口令](wake_mode.h)在 EasyFlash 使用独立的 772 字节记录 `xz_return_v1`，包括两份特征、时长、版本和校验值。原始语音只在内存中短暂处理。[测试](test_wake.c)使用模拟特征验证匹配与存储，不含个人声音数据。

**仅 USB 更新**。请先阅读[扩展分区和回退说明](../../wiki/build.md)。默认构建是原布局 PC2，不带蓝牙音箱。PC2.1 调用方式如下。

~~~powershell
python -X utf8 firmware/xiaozhi_bk7258/build.py ../bk_avdk_smp C:/bk/arm/bin C:/bk/work-xzbt --bt
~~~

PC2.1 is an explicit USB-only build with an extended AP. Read the [partition and rollback notes](../../wiki/en/build.md) before installing. Say “进入蓝牙音箱” while listening online or press F5 to open a two-minute A2DP pairing window. Pause playback and use F6 to [teach the offline return phrase](../../wiki/en/xiaozhi.md#offline-voice-return) twice. F5 or Esc always exits. F7 twice removes the local templates. BLE GATT control and headset calls are outside this application.

## Driver and application boundaries

| Area | Source | Owner |
| --- | --- | --- |
| Dual differential ADC and RX DMA | [pc_mic.c](../picocalc_bk7258/ap/pc_mic.c) | One caller, timed clip or live frames |
| Stereo PWM, ramps and output reference | [pc_speaker.c](../picocalc_bk7258/ap/pc_speaker.c) | AP Timer 3 and PWM2/3 |
| Two-channel echo control and level tracking | [capture.c](capture.c), [speech_level.h](speech_level.h), [gate.h](gate.h) | Voice task, 20 ms blocks |
| Conversation, local tests, Opus and service | [voice.c](voice.c), [mqtt_udp.h](mqtt_udp.h) | Voice task, one session |
| Network policy and phone setup | [network.h](network.h), [portal.c](portal.c), [portal.html](portal.html) | Station policy in worker, HTTP handoff from AP task |
| Settings, events and graphics | [prefs.h](prefs.h), [menu.h](menu.h), [display.h](display.h), [menu_draw.h](menu_draw.h) | LCD task, one menu state |
| Expression and animation | [emotion.h](emotion.h), [avatar.h](avatar.h), [panel_draw.h](panel_draw.h) | Voice publishes a face ID. LCD owns the renderer. |
| Bluetooth sink | [speaker.c](../picocalc_bk7258/ap/speaker.c), [bt_mode.h](bt_mode.h), [bt_output.c](bt_output.c), [bt_pcm.h](bt_pcm.h) | SBC queue, rate conversion and exclusive PWM ownership |
| Host checks | [verify.py](verify.py), [test_network.c](test_network.c), [test_controls.c](test_controls.c), [test_host.c](test_host.c), [test_panel.c](test_panel.c) | No board or service needed |

## Windows build

Use the [pinned SDK and prerequisites](../../wiki/en/build.md). From the repository root, use separate build directories for each application. Compile the host tests with a native GCC. Point `XZ_CJK_FONT` to the Noto Sans SC variable TTF when using a nondefault install.

```powershell
python -X utf8 firmware/xiaozhi_bk7258/verify.py ../bk_avdk_smp
python -X utf8 firmware/xiaozhi_bk7258/preview.py
python -X utf8 firmware/xiaozhi_bk7258/build.py ../bk_avdk_smp C:/bk/arm/bin C:/bk/work-xz
```

Host snapshots in `out/host` are 320 × 320 little-endian RGB565 with synthetic values. The optional preview script uses Pillow to export PNGs to `out/host/preview`. Keep SDK projects, firmware, backups, credentials and audio out of source control. The [MIT license](../../LICENSE) applies to original software. Third-party SDK terms and the [font license](FONT-LICENSE.txt) remain in effect.
