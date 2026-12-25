# RoboMon BK Pico 测试固件与板级 SDK

**Board 2.5 · Audio R2**　|　A9.5 EVT R1　|　BK7258，16 MiB PSRAM　|　原厂 PicoCalc V2.0

[首件历史记录和换麦结果](BENCH.md) · [声音诊断源码](ap/diagnostic.c) · [板级 API](ap/board.h) · [底板 API](ap/picocalc.h) · [串口自动测试](tests/bench_audio.py)

这是独立的板级自检应用。**已经装好小智 PC2.1 且只想听双麦时，直接在主页按 F2，无需刷板。** [小智的蓝牙音箱](../../wiki/xiaozhi.md)用 PicoCalc 内置喇叭，自检的 T、K、录音回听和蓝牙音箱使用外接 J9。

刷入后进入彩条和键盘测试页。小智客户端在另一个工程里，原有小智按键、配网和在线对话在自检应用中不可用。启动时不自动联网、配对、开麦或播放。先用本地信号把输入、输出和无线传输分开测试。

## 1　第一次测试

**先按 F8，再按下表中的单键。** 没有底板也可从板上 USB-C 使用 CH340K，115200 8N1，无流控。每行发一个 `ap_cmd robo` 命令，等本轮结束。串口 `status` 应返回 `BOARD 2.5 / EVT R1` 和 `AUDIO R2`。音量从小开始，喇叭不要靠近耳朵。

| 顺序 | F8 页 | 完整串口命令 | 操作和判断 |
|---|---|---|---|
| 1 | H | `ap_cmd robo health` | 查看 LCD 初始化、键盘 BIOS、底板电量、模组 PSRAM 抽测、SD 首扇区 CRC 和外置 RAM ID |
| 2 | V / B | `ap_cmd robo vol 4` | V 减、B 加。默认 6，范围 0–25。底板滚轮不控制 J9 |
| 3 | E | `ap_cmd robo levels` | 安静 3 秒，记录两路 RMS、P20、P95。功放关闭 |
| 4 | Z | `ap_cmd robo zero` | 同样的位置和环境，功放开启，I²S 持续送零。听是否多出嘶声，检查 `TX / PEAK 0 EMPTY 0` |
| 5 | T | `ap_cmd robo tone` | 不开麦，只走 I²S → U8 → J9。听两声 1 kHz 短音，观察启停爆音 |
| 6 | K | `ap_cmd robo probe` | 保持位置不变。双麦同时测 J9 两次短音。屏上 `1K` 后是第一次的两路响应，串口提供两次和前后背景 |
| 7 | 1 / 2 | `ap_cmd robo mic1` 或 `ap_cmd robo mic2` | 看到 REC，朝板子正中说同一句话，录 3 秒后单独回听指定通道。留意 `PLAY1` 或 `PLAY2` |
| 8 | R | `ap_cmd robo record` | 双路录制，整段选一路回听。观察所选通道、增益、声音是否断续。录放期间 Esc 或 `ap_cmd robo stop` 取消当前长测试 |

录音暂存模组 PSRAM，测试结束或取消后清空录音区，无文件、上传或麦克风直通。K 只播放短音，E、Z、K 均不保留整段录音。比较人声时保持相同距离和方向，先对板子正中，再分别靠近两个声孔。比较 1 和 2 的原始响度要用下文的 raw 命令。板上正在配对或播放蓝牙时先用 A 关闭并等到 `A:OFF`。

### 怎样确认两路录音

用同一音量、距离和声源先后按 **F8 → 1** 和 **F8 → 2**。首件曾出现两路差异，更换两颗麦克风后两段语音都能听清。详见[测量记录](BENCH.md)。CH1、CH2 分别指 DMA 一个 32 位字的低、高 16 位。必须用独立声源逐个靠近声孔才能核对实物 MK1、MK2 与两个数字通道的对应关系。不要仅凭数值把某个麦克风判坏。

### MIC 1 几乎听不见时

功放关闭时测电平，可以排除回听音量和自动增益的影响。**无需重刷。** 没有电脑时按 F8 → E，先测安静环境，再分别靠近两个声孔重复 E。每次等 3 秒结束，记下屏幕上两个数字，左边是 CH1，右边是 CH2。不要用手堵孔、吹气或敲板。

接电脑时关闭占用串口的终端，从仓库根目录运行下面的命令。安装 pyserial 后，按电脑上的回车键分三次采集。先安静，随后分别朝远离 USB-C 的 MK1 和靠近 USB-C 的 MK2 说「一二三」。嘴离声孔约 2 厘米，音量尽量一致。加 `--reverse` 可交换两个声孔的顺序复核，另存时请换文件名。

~~~sh
python firmware/picocalc_bk7258/tests/mic_pair.py COMxx --json pair.json
~~~

脚本只发送 `status` 和 `levels`，保持板上配置，仅保存统计值。脚本用各通道的 P95 比较持续响应，键盘 E 的最终值是整段 RMS。P95 至少为背景两倍且增加至少 4 个计数时提示有明显变化。两次近讲差至少一倍且较强的一次过线，才提示哪个位置较强。该提示线用于快速筛查，未校准。出现削顶、恒值帧或设置变化时先重测。两路都能拾到同一声源，需结合重复测试和实物测量判读。

如果两个位置下 CH1 都贴近背景，先看 [MK1 信号路径与实测数据](BENCH.md#mic1)。

### 如何用示波器对照

**先确认方向。** 正面朝自己、USB-C 向上，靠天线右侧且邻近 M 测点的是 MK1，USB-C 左边是 MK2。翻到背面看 C24 时保持 USB-C 向上。图中的麦克风下方焊盘是透视示意。

![A9.5 EVT R1 双麦走线与测点](MIC-Map.png)

| 电路 | MK1 | MK2 |
|---|---|---|
| 4 脚供电 | 4 脚和 C22 分别通过过孔接内层 3V3 | 4 脚与 C23 在正面短线直连，也有过孔 |
| 2、3 脚地 | 各自打孔接地 | 表层短线相连并接地 |
| 1 脚输出 | 带 TP11 支路，正面至 C18，输出网铜线合计 2.86 mm | 到背面 C24，输出网铜线合计 53.46 mm，5 个过孔 |
| 输入正端 | C18 → U1.17 | C24 → U1.19 |
| 输入负端 | U1.18 经 C19 交流接地 | U1.20 经 C25 交流接地 |

以上按 A9.5 EVT R1 PCB 文件中的线段统计，未计垂直过孔长度。C22、C23 均为 100 nF，C18、C19、C24、C25 均为 1 µF。两路均为单端麦克风输出接带交流参考的输入，未使用模组 MICBIAS。麦克风脚位见 [LinkMems LMA2718T381-OAC02 规格书第 5 页](https://atta.szlcsc.com/upload/public/pdf/source/20240604/982CF1C7238B69E2DA4FED84C4ACD84A.pdf#page=5)。

1. 断电接地夹，选排针 GND，例如物理脚 23。通电后用万用表直流档对地测 C22 下端、C23 左端，设计值约 3.3 V。C22 有电只能确认该测点，不能证明 MK1 的 4 脚焊通。不要把表笔伸到金属壳下方。
2. 示波器先用 10× 探头、交流耦合、10 mV/格、1 ms/格起步，按波形调整。先测 TP11，再测 C24 上端。相同距离对两个麦克风分别说同一句，比较安静和说话时的波形。检查 ADC 路径时按 F8 → E 保持采集开启，不要回放高噪声通道。
3. 若 TP11 已经持续嘈杂，而 C24 上端能清楚跟随声音变化，优先查 MK1 的供电、接地、输出焊点、声孔及本体。若 TP11 正常，继续沿 C18 上下端、U1.17 和 C19、U1.18 排查。对照时只比较交流分量，耦合电容两端直流值可以不同。通断检查应在完全断电后进行，只测同一段铜线，不能用电容两端是否蜂鸣判定好坏。

主机工具 `bench_audio.py` 在 probe 后逐路显示前背景、两声、后背景。两声都达到较高背景的两倍且至少多 3 个计数才提示能分辨。削顶或恒值帧时标为无效。这是实测筛查提示，不能用于判定器件合格。板上 R2 屏幕仍只显示第一声。见[重焊后实测](BENCH.md)。

### 如何定位杂音

| 对照现象 | 下一步 |
|---|---|
| E 时已有单路大峰值、平直帧或持续失衡 | 不开喇叭复测。在同一距离分别对两个声孔说话。核对声孔、焊接、耦合电容和 3V3。记录是否随重新启动而换路 |
| Z 比 E 明显更吵，数字 PEAK 为零 | 比较 U8 开关、3V3 纹波、回流、喇叭线与麦克风走线。两次测量的环境声也会变化 |
| T 已有杂音，K 的 A、B 都弱 | 查 J9、负载、供电和 I²S 波形。短音不用麦克风输入，也不用蓝牙和编解码 |
| T 清楚，只有回听吵 | 同一声源比较 raw1 / raw2 与 mic1 / mic2，检查 ADC 削顶和增益是否放大底噪 |
| 本地清楚，蓝牙断续 | 看 `status` 的 PACKETS、FRAMES、DROPS 和 PEAK，并检查手机媒体音量。回到小智后另查网络缓冲、AEC 参考与打断门限 |
| 重启、TIMEOUT、RX FULL 或 EMPTY 非零 | 本轮无效。先排供电和调度，再调增益。功放掉电或数字削顶不能靠提高音量修复 |

## 2　命令与参数

以下各项均以 `ap_cmd robo ` 开头。参数为十进制，重启后复位。修改后用 `status` 核对。长测试期间，除 stop 外的命令等到板级任务空闲再处理。

| 指令 | 用途与限制 |
|---|---|
| `status` | 版本、VOL、ADC、PGA、SYNC、BK 电源、Wi-Fi、BLE、A2DP、LED 和扫描数。A2DP 的 PEAK 读取后清零 |
| `mic` | 保留的快速峰峰值检查，固定 ADC 45，跳过最前 32 ms，观察后 96 ms。调参请用 levels 或 probe |
| `gain 45` | 两路 ADC 数字增益码 0–63，默认 45。按 SDK 头文件 45 对应 0 dB。一次只改一个参数 |
| `pga 0` | 两路模拟增益码 0–15，默认 0。本机在 4 档测到更大波动，避免把提高 PGA 当作修复 |
| `sync 0` | 0 沿用驱动初始化，1 仿照 SDK 双麦 ATE，将 REG19 复制到 REG27。日志输出复制前后值。只限此 SDK 与目标芯片 |
| `raw1`、`raw2` | 强制通道，固定 1 倍回听。保留去直流、首尾淡变和 J9 总音量，未导出 ADC 原始文件 |
| `vol 0` | 录放流程仍运行，数字输出为零。功放关闭的输入基准用 levels |
| `stop` | 中止正在执行的 levels、zero、probe 或录放，释放 DMA 并关功放。短音在不到 1 秒内自行结束 |

### 采样、回听和判读

- ADC 两路同步，16 kHz，16 位有符号 PCM。初始化等待 160 ms，另丢弃 10 个 20 ms 帧，此时已经运行去直流滤波。统计 150 帧，每路 48,000 点。`RX / MS` 包含 200 ms 预热，目标约 3200 ms。`HIGH` 是读环形缓冲前观察到的最大样本对数，接近 2560 有积压风险。
- RMS、PK 是去直流后的整体均方根和绝对峰值。DC 是原始有符号平均值。CLIP 是原始绝对值至少 32760 的采样数，FLAT 是整帧完全相同的帧数，QUIET 是 RMS ≤3 的帧数。P20、P95 是 20 ms 帧 RMS 的百分位。数字幅值不能直接换算声压级。
- `BIN1 / OFF … A … B … AFTER …` 对应 CH1 的 1 kHz 相干幅值。OFF、AFTER 是短音之前和之后的数字静音段，此时功放仍开。A、B 取两个短音中段各 6 帧的中位数。CH2 看 BIN2。比较通道或两次响度时先确认响应高于背景。K 的 IMBAL 采用第一声两路相差超过 8 倍的提示线，E 和回听按整段 RMS 比较。这些均为排查提示。
- 自动选路使用持续幅度变化、低分位背景和削顶计数，避免两路直接相加造成相消。回听固定整段增益，`GAIN_Q8 / 256` 为倍率。若 P95 ≤48 或低于 2 × P20 + 16，保持 1 倍。否则以峰值 24000 为目标，限制背景增益和最大 32 倍。阈值来自这块板的初测，弱语音也可能落在门限内。详见 [audio_meter.h](ap/audio_meter.h)。
- J9 数字缩放为 `sample × VOL / 40`，左右槽复制同一样本。25 档为输入幅值的 62.5%，不表示物理功率。短音输入峰值 8192，4 档对应输出峰值 819。独立短音共送 10,320 帧，另有 640 帧启动零值。录放首尾淡变各 10 ms，尾部补零并排空队列，关闭功放后停 I²S。EMPTY 是追加数据前观察到的空队列次数，不能排除所有瞬态干扰。
- 本地录放先停 ADC 再播放，不经过自动增益、回声消除、降噪、端点检测、Opus 或联网。K、Z 采用独立收发 DMA。只在本地结果稳定后再比较在线语音。

## 3　硬件与整板回归

| 路径 | BK 端与器件 | 自检 |
|---|---|---|
| 屏幕 | SPI1 P2/P3/P4/P5，P8 DC，P25 RESET。320 × 320，RGB666 | 首屏彩条，F1 背光，F8 → P 送 12 帧基准图 |
| 键盘和底板电池 | P35/P36，I²C 0x1F | BIOS、BAT、按下/长按/松开键码，F2 键盘背光 |
| 底板声音 | P22/P23 PWM | F3 左、F4 右。与 J9 分开验证 |
| SD 与外部 RAM | P14–17、P34 检测，RAM P38/39/32/33/43/42 | F5 只读 LBA0 校验 CRC，F6 只读 0x9F ID。H 另对模组 PSRAM 分配的 64 KiB 写读两轮图案 |
| 串口 | P41/P40 UART2，P11/P10 CP UART0 | F7 底板 UART2 发送。板上 USB-C 用 UART0 |
| BK 电源与 LED | P12/P13，CW2015 地址 0x62，P30 告警，P18/P19 状态，P37 LED3 | F8 → L 或 led。BK NO ACK 与底板 BAT 独立 |
| 模拟麦克风 | MK1 → C18 → U1.17，C19 接 MICN1。MK2 → C24 → U1.19，C25 接 MICN2 | 四颗耦合电容设计值 1 µF。TP11 在 MIC_OUT。检查顶进声孔未被泡棉或外壳遮住 |
| J9 | P6 BCLK、P7 LRCK、P9 DOUT、P29 CTRL，U8 NS4168 | 只映射 I²S TX，P8 始终给 LCD。断电接喇叭到 J9.1 与 J9.2 之间。两端均为功放输出，不能接地或接普通示波器地夹 |
| 无线 | 经典蓝牙 SBC、BLE 和 Wi-Fi | F8 → A 或 audio 开关配对窗口，F10 或 ble 开关 BLE，F9 或 scan 扫描。优先用键盘连临时热点，leave 断开，避免串口回显口令 |

`health` 的 SYS 汇总 LCD 驱动状态、键盘、底板电量通信和 64 KiB 抽测。SD NA 表示未检测到卡，RAM 为外部 ID。`RC 0` 成功，-1 I/O、-2 超时、-3 NACK、-4 参数、-5 应答异常、-6 CRC、-7 无卡。屏幕颜色、按键实感、无线连接、音质和全容量内存仍要分开验收。

### 喇叭音量的硬件限制

本地 EVT R1 设计的 BOM 与连接表显示 U8 供电为 3V3，输出到 J9 正、负两线各串 5.6 Ω（R38、R39，1206，250 mW）。应断电核实实际贴装值和喇叭阻抗。理想电压源带 8 Ω 纯电阻时，负载电压约为 8 ÷ (8 + 11.2) = 41.7%，相对同一电压源直接驱动约 −7.6 dB，负载功率约为 17.4%。4 Ω 时电压约 26.3%，约 −11.6 dB。真实喇叭阻抗随频率变化，本次没有测输出电压或声压。

[NS4168 数据手册 V1.2](https://pdf.data.kynix.com/r/datasheets/04aba3168248e67c38dd0a24fbd44cbd.pdf) 的 2.5 W 条件是 5 V、4 Ω，不能直接套用到这块板。保留限流元件。评估硬件改版前，先测负载、电流、温升、供电余量和差分输出。参见[供电与接线说明](../../wiki/hardware.md)。

## 4　从源码到固件

### 版本、环境和目录

从仓库根目录运行。使用同一份仓库快照里的源文件和脚本，记录 `git rev-parse HEAD` 以便复现。Beken [bk_avdk_smp](https://github.com/bekencorp/bk_avdk_smp/tree/c3b560f3b972db7bf3883edaffa3b49060a865cd) 固定为 `release/v3.1.1.9`，提交 `c3b560f3b972db7bf3883edaffa3b49060a865cd`。使用完整 SDK。Windows 需要主机 GCC、Git、Python、SDK Python 依赖、CMake、Ninja、MSYS2 和独立的 GNU Arm 10.3-2021.10 工具链。路径使用无空格的短目录。

~~~powershell
git clone --depth 1 --branch release/v3.1.1.9 https://github.com/bekencorp/bk_avdk_smp.git C:/bk/sdk
git -C C:/bk/sdk rev-parse HEAD
$env:PYTHONUTF8 = "1"
$pc = "firmware/picocalc_bk7258"
python "$pc/verify.py" --cc C:/msys64/mingw64/bin/gcc.exe
python "$pc/build_windows.py" C:/bk/sdk --toolchain C:/bk/gcc-arm-none-eabi-10.3-2021.10/bin --work C:/bk/diag25
python "$pc/package_test.py" C:/bk/sdk C:/bk/diag25
~~~

第一次准备 SDK 依赖和 Linux 构建环境参考[构建指南](../../wiki/build.md)。已配置好软件包的 Linux 环境可以运行 `python3 firmware/picocalc_bk7258/prepare.py ../bk_avdk_smp --build`。本次实机构建使用原生 Windows。CMake、Kconfig 和链接器可能有 SDK 警告，须核对构建退出码以及 BIN、MAP 和校验脚本的结果。仅生成工程不会编译可烧录文件。

- [prepare.py](prepare.py) 在 `out/picocalc` 生成临时项目，保留官方双核模板和分区，配置 16 MiB PSRAM。改动源文件后重新生成。不要直接维护生成目录。
- [build_windows.py](build_windows.py) 顺序执行 pre、apinit、ap、cpinit、cp、package。SDK 或 Kconfig 变化后使用独立的新工作目录。仅修改 AP 源码时，有已完整构建的工作目录可加 `--steps pre ap package`。如果改了共享内存布局或 CP 也需完整重建。
- [package_test.py](package_test.py) 使用 SDK 的 CRC16 实现重新计算引导、CP、AP 每 32 字节的两个校验字节，核对分区、内存、AP 向量、版本和链接符号，生成 `out/release` 下的两个镜像及 `SHA256SUMS`。编译时间戳可能使不同构建的哈希不同。
- [verify.py](verify.py) 只用主机 GCC，验证引脚、总线、电量、显示、模拟 SD、音频算法及快捷键。不测模拟电路。小智使用 `pc_mic.c` 和 `pc_speaker.c`，扩展版与自检共用 `speaker.c`。改动共用代码后还要运行 `python firmware/xiaozhi_bk7258/verify.py C:/bk/sdk`，需要 Pillow 和 Noto Sans SC 可变字体。

### 分区与下载

**下表只适用于原版 1156 KiB AP 布局。** 小智 PC2.1 的 `--bt` 构建使用 1700 KiB AP。已经装了扩展版的设备先按[分区与恢复说明](../../wiki/build.md)核对原备份、扩展区及通信核。不能用下方原布局命令代替回退。布局不明、缺少可恢复备份或串口不稳定时停止。

 同一地址不能同时保留小智与板级测试应用。刷回小智需要适用于该引导、CP 和板号的独立小智镜像。未核实布局的板子先停在识别步骤。

| 文件 | 物理起点 | 使用条件 |
|---|---|---|
| `board25-ap-0x165000.bin` | `0x165000` | 已核对兼容引导、CP、16 MiB PSRAM 和同一张分区表。带行内 CRC，末尾按 4 KiB 填充。禁止写到地址 0 |
| `all-app.bin` | `0x000000` | SDK 完整包，含引导、CP 和 AP。仅在需要全套初始化且已核实匹配时使用。本次不提供二进制包 |
| `bk7258_ap/app.bin` | 不直接烧录 | 裸 AP 数据，供打包与链接检查 |

引导占 `[0, 0x11000)`，CP 占 `[0x11000, 0x165000)`，AP 上限 `0x121000` 字节，结束边界 `0x286000`。后方还有 OTA、用户配置和校准区。不要整片擦除。板级自检自身不会重置小智配置。请注意小智网络凭据可能仍在配置区。

以下命令仅针对已确认兼容的 AP 更新，示例使用 Windows BK Loader。先在独立目录核实设备插拔变化，关闭串口终端，核对 SHA256SUMS，并遵循[硬件说明](../../wiki/hardware.md)单路供电。输出目录必须可写。本文以 COMxx 为占位符，请按实际端口替换。断电取下底板，断开 J11，只用 BK USB-C。先将完整备份保存在仓库外。

~~~powershell
$port = "COMxx"
$ap = (Resolve-Path "firmware/picocalc_bk7258/out/release/board25-ap-0x165000.bin").Path
$length = (Get-Item -LiteralPath $ap).Length
if ($length -le 0 -or $length -gt 0x121000 -or $length % 4096) { throw "Check AP size" }
$expected = (Get-Content -LiteralPath (Join-Path (Split-Path $ap) 'SHA256SUMS') |
    Where-Object { $_.EndsWith('  board25-ap-0x165000.bin') })
if (@($expected).Count -ne 1 -or (Get-FileHash -LiteralPath $ap).Hash -ne ($expected -split ' ')[0]) { throw "Check SHA256SUMS" }
bk_loader.exe download -p $port --reset_type 0 -g 160 -b 921600 -r -i $ap -s 0x165000
if ($LASTEXITCODE -ne 0) { throw "AP download failed" }
~~~

下载后等待复位。在同一 PowerShell 会话中进入仓库外的空目录，按刚才生成的 AP 文件长度读回。以下只核验本次写入范围。完整原布局 AP 的读回长度为 `0x121000`，另见[整区备份和读回](../../wiki/build.md)。

~~~powershell
$range = 'verify.bin@0x165000-0x{0:X}' -f $length
if (Get-ChildItem -File -Filter 'verify*.bin') { throw "Use an empty directory" }
bk_loader.exe read -p $port --reset_type 0 -g 160 -b 921600 -r -f $range
if ($LASTEXITCODE -ne 0) { throw "Readback failed" }
$readback = @(Get-ChildItem -File -Filter 'verify*.bin')
if ($readback.Count -ne 1 -or $readback[0].Length -ne $length) { throw "Readback size mismatch" }
if ((Get-FileHash $readback[0].FullName).Hash -ne (Get-FileHash $ap).Hash) { throw "AP mismatch" }
~~~

再次复位。核对 `AUDIO R2`、`LCD 320x320 / INIT OK`、键盘 BIOS 和 `status`。若无法启动，先检查串口、供电、地址、镜像类型和 CRC，停止重复写入。核对兼容性后用已验证的同布局 AP 恢复。厂商 SDK、下载工具及私有配置不随本包分发。

## 5　自动复测与二次开发

### 串口自动化

~~~powershell
python -m pip install pyserial
python -m serial.tools.list_ports -v
python firmware/picocalc_bk7258/tests/bench_audio.py COMxx health levels zero tone probe --vol 4 --json board.json
python firmware/picocalc_bk7258/tests/bench_audio.py COMxx levels zero --repeat 3 --json idle.json
python firmware/picocalc_bk7258/tests/bench_audio.py COMxx record mic1 mic2 raw1 raw2 --vol 0 --json playback.json
python firmware/picocalc_bk7258/tests/bench_audio.py COMxx health --vol 6 --gain 45 --pga 0 --sync 0
~~~

每个 JSON 文件用新名字。脚本限定 CH340K，检查 Board 2.5 Audio R2 握手、参数回读、帧数、时长和输出峰值等，输出只保留数字与状态。最后一个命令恢复默认档位。脚本通过只表示相应数据流正常，仍需检查 JSON 中的 SD、RAM、CLIP、FLAT、两路响应和实际听感。

### 实现入口与约定

| 模块 | 入口与约束 |
|---|---|
| [板级任务](ap/board.c) | `rm_init` 配置功放与 LED、注册 robo，`rm_poll` 处理队列。串口只投递命令，stop 用原子标记通知长测试 |
| [交互](ap/demo.c) | `pc_run`、`pc_health`、`rm_progress`。键盘和显示由单任务操作。应用通过 `rm_test` 执行本地测试，先检查蓝牙占用 |
| [测量](ap/diagnostic.c) | `rm_config` 校验参数，`rm_diagnostic` 管理预热、采集、播放、超时和清理。RX 环形缓冲位于片上 RAM，双路录音占 192,000 字节 PSRAM |
| [发送](ap/audio.c) | `rm_stream_start(rate)` 支持 16/32/44.1/48 kHz，`rm_stream_push(pcm,frames,channels)` 每次最多 128 帧，返回接收帧数。满时返回 0，调用者需限时重试。`rm_stream_stop` 拉低功放使能并释放 DMA 和 I²S |
| [底板端口](ap/bk_port.c) | `pc_exchange`、`pc_lcd_tx`、`pc_frame_alloc/free`。SPI1 只做显示，避免使用会抢占 P8 的四线 I²S 默认映射 |
| [蓝牙音箱](ap/speaker.c) | 回调入队，解码线程按 SBC 帧发送，满时最多等 6 ms 后计丢帧。蓝牙实听需另验，不与本地诊断同开 |

SDK 交叉检查入口为 [ADC 初始化](https://github.com/bekencorp/bk_avdk_smp/blob/c3b560f3b972db7bf3883edaffa3b49060a865cd/ap/middleware/driver/audio/aud/aud_adc_driver.c)、[公共模拟寄存器初始化](https://github.com/bekencorp/bk_avdk_smp/blob/c3b560f3b972db7bf3883edaffa3b49060a865cd/ap/middleware/driver/audio/aud/aud_common_driver.c)、[BK7258 HAL](https://github.com/bekencorp/bk_avdk_smp/blob/c3b560f3b972db7bf3883edaffa3b49060a865cd/ap/middleware/soc/bk7258_ap/hal/sys_hal.c) 和[官方 ATE 双麦路径](https://github.com/bekencorp/bk_avdk_smp/blob/c3b560f3b972db7bf3883edaffa3b49060a865cd/ap/components/bk_cli/uart_debug/command_ate_audio.c)。这个目标的部分 mic2 HAL 接口为空，公共初始化另行写入 REG27，所以单看接口返回值不足以判断某路是否启用。实测细节见[上板记录](BENCH.md)。
