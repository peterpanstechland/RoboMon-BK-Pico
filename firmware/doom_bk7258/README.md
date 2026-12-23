# RoboMon BK Pico × PicoCalc · DOOM R3.3

**源码备份 · Source snapshot**　[操作](#操作) · [测试摘要](bench.txt) · [开发板 Wiki](../../wiki/index.md) · [引脚图](../../wiki/pinout.md)

这是在 A9.5 EVT R1 首件上跑过的 R3.3 移植代码。硬件为 BK7258、16 MiB PSRAM、ClockworkPi PicoCalc 原厂底板、原装键盘和 J9 喇叭。首件约 13 秒出现首帧，第一关实玩平均 20.47 FPS。R3.3 修正了上一版音乐速度与音高，输出走 48 kHz I²S。

仓库只保存移植代码、工具、测试和文档。**没有包含引擎本体、IWAD、音乐与图像资源、生成的表、固件镜像、串口原始日志或 Flash 备份。** 下文实机结果来自历史版本。本次备份没有改写开发板。

This archive contains the BK7258 port and its tests. Supply your own authorized inputs locally. The upstream engine, game data and device images are excluded. See the [English board guide](../../wiki/en/index.md) for the hardware.

## 恢复和复测

先完整检出开发板仓库，保留相邻的 [picocalc_bk7258](../picocalc_bk7258/) 目录。原版 16 个 C、头文件和 Python 文件保持原样，另附 [host_check.py](host_check.py) 便于用电脑复测。脚本不会打开串口或访问网络，运行时在系统临时目录展开所需文件，结束后清理。

1. 准备 Python 3、主机 GCC 和 Python 包 `lz4`。Windows 验证环境使用了 MinGW-w64 GCC。不要用 `python -O`，回归测试依赖断言。
2. 自行准备 [PureDOOM 固定版本](https://github.com/Daivuk/PureDOOM/tree/355cfbd16fac119718879239336ee2ea408886bd) 的 `PureDOOM.h`，保留原始换行。另备有权使用的 DOOM 1.9 共享版原始 `doom19s.zip`。下列相对路径从仓库根目录开始，输入文件放在仓库外。
3. 运行以下两条命令。脚本核对输入哈希，只读取归档中的 IWAD，不运行 DOS 安装程序。它会在本机生成适配头文件、查找表和测试数据，再编译运行测试。

~~~sh
python -m pip install lz4
python -X utf8 firmware/doom_bk7258/host_check.py ../engine/PureDOOM.h ../doom19s.zip
~~~

预期最后一行是 `PASS DEMO1 twice + E1M1 input`。两轮回放各 5,026 个计时步。声音测试覆盖九关乐谱、枪声和静音，并验证 110,250 个源采样对应 480,000 帧输出。主机测试不依赖真实屏幕或喇叭，也不能验证实物声音和帧率。

| 外部输入 | SHA-256 |
| --- | --- |
| PureDOOM.h | `0b5a79f28a5a3572ecd5320bea2a59eec1fcd7290b79e2d010a0f0951d1cb243` |
| doom19s.zip | `cacf0142b31ca1af00796b4a0339e07992ac5f21bc3f81e7532fe1b5e1b486e6` |

## 工程结构

| 文件 | 职责 |
| --- | --- |
| [adapt.py](adapt.py)、[game.c](game.c)、[port.h](port.h) | 将外部引擎适配为内存只读接口，提供键盘、计时和回放入口 |
| [pack.py](pack.py)、[assets.c](assets.c) | 本地分块压缩、解压和 CRC 检查，`assets.c` 仅包含读取逻辑 |
| [play.c](play.c)、[pipeline.c](pipeline.c) | PicoCalc 键盘、测试命令、双任务绘制和分块送屏 |
| [sound.c](sound.c)、[mix.c](mix.c) | J9 音频队列、MUS 合成、采样音效与重采样 |
| [stage.py](stage.py)、[verify.py](verify.py) | 准备 BK7258 双核工程并核对打包边界。完整校验另需原 2.4 参考镜像 |
| [test.c](test.c)、[checklogs.py](checklogs.py) | 主机回归和历史串口数据统计，后者需本机原始记录 |
| [bundle.py](bundle.py) | 首件使用过的本地归档脚本。其输出会包含游戏资源和固件，务必留在本机 |

## 目标板构建说明

沿用[板级环境](../../wiki/build.md)里的 Beken SDK `release/v3.1.1.9` 和 GNU Arm Embedded 10.3。硬件移植依赖相邻目录中的 `prepare.py`、`build_windows.py` 和 `ap/`。引擎用 32 位枚举单独编译，将大块静态数据放进 PSRAM。Windows 下可从仓库根目录准备 AP 工程，按实际目录替换参数。

~~~powershell
python -X utf8 firmware/doom_bk7258/stage.py ../bk_avdk_smp C:/bk/arm/bin ../engine C:/bk/r33 pre apinit
~~~

`pre apinit` 只执行工程生成和 AP 配置。后续步骤为 `ap cpinit cp package`。本地编译产物、数据区文件和原始参考镜像均需另行准备。原 AP 占用约 99.7% 的应用分区，工具链、代码和路径变化都可能影响大小。请核对实际分区与引导版本，切勿直接套用其他板子的偏移。

## 操作

| 按键 | 功能 |
|---|---|
| F1 | 开始或重新开始 E1M1 |
| ↑ / ↓ 或 W / S | 前进、后退 |
| ← / → 或 A / D | 左右转身 |
| 逗号、句号 | 左右平移 |
| Z | 开火 |
| X 或空格 | 开门、按开关 |
| C | 按住跑步 |
| 1–7 | 切换已有武器 |
| Tab | 地图 |
| Esc / Enter | 菜单、确认 |
| F2 | 默认 49 MHz 请求配合 DMA 送屏，花屏时切换至 26 MHz 兼容模式 |
| F3 | 依次切换音乐和音效、仅音效、静音 |
| F4 | 试播手枪音效，不消耗子弹。静音时无声 |
| F5 | CPU 回放测试，冻结送屏，完成后在顶部显示结果。期间关闭游戏音频，可按 Esc 退出 |
| F6 | 每帧送屏的回放测试，期间关闭游戏音频。可按 Esc 退出 |
| F7 | 从头播放 DEMO1 |
| F8 | 直接测试 J9，三声短音绕过游戏静音，仍受总音量控制 |
| V / B 或 F9 / F10 | 降低、提高 J9 数字音量，每次调整 2 个百分点，范围 0–25%，开机 14% |

测试后按 F1 恢复游戏。原厂键盘用 Shift 加 F1–F5 输入 F6–F10。R3.3 为只读的独立应用，没有保存进度和联网功能。2.4 的硬件测试界面由游戏应用替代。原厂键盘固件未修改。串口 115200 8N1 支持 `ap_cmd doom status`、`play`、`demo`、`bench`、`lcd`、`speed`、`audio`、`test`、`tone`、`down`、`up`，每条命令均需带 `ap_cmd doom` 前缀。

## 喇叭和屏幕

- 用已验证的 J9 外接喇叭。此固件只打开 BK 板上的 NS4168 功放。PicoCalc 底板的音量滚轮对 J9 无效。使用 V、B 两键，屏幕下方会显示音量。R3.3 不启用蓝牙、PicoCalc 原厂功放的 PWM 输出或双麦采集。
- P6、P7、P9 分别用于 I²S 时钟、帧同步和数据输出，P29 控制功放。P8 留给 LCD。I²S 传输左右相同的单声道混音。游戏音效来自共享版的原采样，最多同时四个，无空间定位。八声部简易合成器演奏 E1M1–E1M9 的 MUS 乐谱，音色有别于 DOS FM 声卡。
- 完整 320 × 200 图像居中显示。显示任务按 16 行分块转换颜色并通过 DMA 写入。游戏在发送期间绘制下一帧，键盘独立轮询。按 F2 可切换显示模式。

## 实机记录

- R3.3 写入 AP 的 1,179,520 字节均与读回数据相符。首次启动约 13 秒出现画面。首件确认校正版画面流畅，J9 音乐与枪声正常。第一关累计 1,360 帧平均 20.47 FPS，含约 9 秒的静音对照。R2 在同一关为 4.27 FPS，两次实玩路线不同。
- 第一关起点的短时对照采用已完成的整帧数之差除以板端经过时间。开音乐及音效时，第 33–195 帧相隔 7.887 秒，约 20.54 FPS。静音时，第 234–395 帧相隔 7.818 秒，约 20.59 FPS。静音保持 I²S 传输零值。未对面板物理刷新率做测量。
- 在板端时钟计得的 66.306 秒内，平均每秒消耗约 11,064 个源采样，与标称值相差约 0.35%。这是软件计数估算。GAP 为 0。帧率、静音、计数变化和音频恢复均由 checklogs.py 核算。见[首件测试摘要](bench.txt)。

## 前版对照

- R2 在第一关走动开火时记录到 195 帧，累计 4.27 FPS。R3.2 同关开音乐及音效，在第 1,042 帧累计 20.47 FPS。两次由玩家实际操作，路线有差异。记录以已完成的 LCD 整帧为准。R3.2 在首件上确认画面、音乐与枪声均正常。
- R3.2 固件逐字节读回相符。键盘 BIOS 0x16。4,196,020 字节 IWAD 展开并通过 CRC 用时 10.499 秒。1,042 帧时平均 SPI 写入约 39.49 ms，颜色转换约 6.54 ms。CPU 绘制与送屏并行，统计时间有重叠。J9 的 GAP 是音频任务观察到的空队列或写入失败次数，当时为 0。
- R3.2 请求 44.1 kHz，实际 DMA 吞吐约 48.2 kHz。高速 SPI 与音频共享时钟，按四倍插值时音乐和音效偏快约 9%。
- 电脑端已验证九关乐谱、手枪音效、静音、回放及移动。DEMO1 一轮 5,026 个游戏计时步内有 7 次重载，与 R2 一致。回放尚未证明与 DOS 原版逐帧同步。F5 不送屏，结果不能与实玩帧率直接比较。

## 第三方内容

上游的 [LICENSE](https://github.com/Daivuk/PureDOOM/blob/355cfbd16fac119718879239336ee2ea408886bd/LICENSE) 与 [README](https://github.com/Daivuk/PureDOOM/blob/355cfbd16fac119718879239336ee2ea408886bd/README.md) 保留各自的说明。仓库的 MIT 声明不覆盖外部引擎、原作素材或 SDK。
