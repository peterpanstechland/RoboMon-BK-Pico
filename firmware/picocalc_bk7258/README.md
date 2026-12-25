# PicoCalc · RoboMon BK Pico

**A9.5 EVT R1 / BK7258 / ClockworkPi PicoCalc V2.0**

[中文开发指南](../../wiki/picocalc.md) · [English driver guide](../../wiki/en/picocalc.md) · [在线文档](https://peterpanstechland.github.io/zh-Hans/docs/projects/2026/bk-pico/picocalc) · [Pin map](../../hardware/Pinout.csv)

保留原厂底板控制器固件。装板前断电，装上后只用底板电源，BK USB-C、J11 留空。内置喇叭应用无需接 J9。

## Board 2.5 · Audio R2

[自检 SDK 手册](SDK.md) · [双麦测点图](MIC-Map.png) · [首件记录](BENCH.md) · [原始统计](tests/evt_r1_audio_r2.json) · [English quick start](../../wiki/en/picocalc/board.md)

板级自检用 F8 进入测试页。先按 H 检查底板，E 看两路电平，接好 J9 后从低音量开始，Z 检查送零，K 对比两次短音。按 1 或 2 分路录放，R 自动选路，Esc 取消。回听数据只在板上内存中暂存。首件更换两颗麦克风后，两路都能听清。

只想用内置喇叭时选下方 `speaker` 示例，或在[小智](../../wiki/xiaozhi.md)按 F2。Board 2.5 按原版 AP 分区构建，已用 PC2.1 扩展布局的板请先看[回退说明](../../wiki/build.md)。

## 选择示例 / Choose an application

| Target | 适用场景 | 快捷键 | 入口 |
| --- | --- | --- | --- |
| `board` | 屏幕、控制器、存储、UART、板载硬件和无线自检 | F1–F10 | [demo.c](ap/demo.c) |
| `speaker` | 内置喇叭、音量轮、双麦录音与回听 | S 静音、P 左右、V 回听、G 人声档、N/B 数字音量 | [speaker_demo.c](examples/speaker/speaker_demo.c) |

From the repository root, run the host tests and stage the selected application. Supply the [pinned SDK](../../wiki/en/build.md) separately. Add `--build` on Linux with its SDK environment active.

```sh
python -X utf8 firmware/picocalc_bk7258/verify.py
python -X utf8 firmware/picocalc_bk7258/prepare.py ../bk_avdk_smp --app speaker
```

Windows 使用 [build_windows.py](build_windows.py)。[首次构建](../../wiki/picocalc/start.md) 给出工具链路径、上电和恢复步骤。两个应用使用不同的输出目录。指定 `--work` 时也要分开。默认目标保持为 `board`。不包含 SDK、固件和采集音频。

## 驱动索引 / Driver map

| 功能 | 实现与接口 | 指南 |
| --- | --- | --- |
| 引脚、启动与总线 | [picocalc.h](ap/picocalc.h) · [bk_port.c](ap/bk_port.c) · [usr_gpio_cfg.h](ap/usr_gpio_cfg.h) · [Module.csv](Module.csv) | [引脚](../../wiki/pinout.md) |
| 320 × 320 屏幕 | [pc_lcd_init / fill / blit / indexed](ap/picocalc.c) · [pc_font.h](ap/pc_font.h) | [SPI 与显示](../../wiki/picocalc/display.md) |
| 键盘与背光 | [pc_keyboard_read / pc_light](ap/picocalc.c) · [pc_exchange](ap/bk_port.c) | [STM32](../../wiki/picocalc/keyboard.md) |
| 底板 BAT 和 BK J11 | [pc_read_battery](ap/picocalc.c) · [CW2015 / BQ25185](ap/bk_battery.h) · [rm_power](ap/board.c) | [电量](../../wiki/picocalc/battery.md) |
| 内置喇叭与滚轮 | [pc_speaker.h](ap/pc_speaker.h) · [pc_speaker.c](ap/pc_speaker.c) · [PWM](ap/pc_pwm_duty.h) | [播放](../../wiki/picocalc/speakers.md) |
| 双麦、语音增益 | [pc_mic.h](ap/pc_mic.h) · [pc_mic.c](ap/pc_mic.c) · [meter](ap/audio_meter.h) · [gain](ap/pc_voice_gain.h) | [采集](../../wiki/picocalc/microphones.md) |
| microSD、外部 RAM、UART2 | [storage.c](ap/storage.c) · [bk_port.c](ap/bk_port.c) | [扩展接口](../../wiki/picocalc/storage.md) |
| LED、J9、Wi-Fi、BLE、A2DP | [board.c](ap/board.c) · [audio.c](ap/audio.c) · [radio.c](ap/radio.c) · [ble.c](ap/ble.c) · [speaker.c](ap/speaker.c) | [板载功能](../../wiki/picocalc/board.md) |
| 显示性能测试 | [bench.c](ap/bench.c) · [bench.h](ap/bench.h) | [模拟测试](tests/test.c) |

## 复用规则 / Integration rules

- `ap/` 放硬件和协议实现。`examples/speaker/` 单独选择应用源文件。改业务逻辑无须编辑 SDK。生成项目与二进制留在 `out/`。
- 一个工作任务独占显示、采集与播放。先调用 `rm_pin_setup`、`pc_hw_setup` 和 `pc_lcd_init`。在任务中调用阻塞 API。中断只消费预先转换的样本，不在中断中访问 PSRAM、分配或打印。
- 内置扬声器占用 P22/P23、PWM2/3、AP Timer 3。不要并行调用 `pc_beep`。P8 留给 LCD DC。J9 经 I²S 输出，蓝牙的 `speaker.c` 和底板的 `pc_speaker.c` 属于不同链路。
- S/P/V 是本地功能。串口 `ap_cmd spk ?` 可查版本，串口没有录音入口。C 接口使用显式样本数与返回码。调用者负责清理自己的音频缓存。
- 新增 C 文件使用 C11，接口按 `pc_` / `rm_` 区分底板和 BK 板，私有状态用 `static`。按 [.clang-format](.clang-format) 排版，保持 SDK 头文件顺序。引脚与寄存器变更要同步更新主机测试和中英文文档。
- 自研代码遵循仓库的 [MIT 许可](../../LICENSE)。外部 SDK 与硬件资料遵循各自许可。

## 验证范围 / Verification

SPK 1.3 在首件上实听确认左右喇叭、模拟滚轮、试音收尾和双路人声回放，默认 G VOICE 2/3。公开版把采集逻辑从界面中独立出来。它通过了主机测试与 BK7258 双核编译，尚未重新刷入实板。未做声压、失真、实际电芯续航测量。

Host tests cover board mappings, bus errors, display and control events, gauge conversions, storage protocol, all 65,536 signed PCM codes at four levels, bias transitions and voice processing. The published split was rebuilt with the pinned SDK. The listening checks apply to the pre-refactor SPK 1.3 unit.
