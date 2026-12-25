# 03 · 构建、下载与恢复

[目录](index.md) · [上一章](pinout.md) · [下一章](picocalc.md) · [English](en/build.md)

**Board 2.5 · Audio R2**　[自检手册](../firmware/picocalc_bk7258/SDK.md) · [双麦测点图](../firmware/picocalc_bk7258/MIC-Map.png) · [首件记录](../firmware/picocalc_bk7258/BENCH.md)

请为 `board` 使用原版 AP 布局。构建后运行 [package_test.py](../firmware/picocalc_bk7258/package_test.py) 重新核对分区和 CRC。PC2.1 扩展版的回退要求见第 3.1 节。

## 1 · 固定 SDK

从 [立创开发环境说明](https://wiki.lckfb.com/zh-hans/bk7258md/basic/programming-environment-setup.html)准备工具。以下命令从短路径运行，避免路径含空格。使用 Python 3.11、Git、主机 GCC 和独立 Python 环境。目标板还需要 SDK 的 Python 依赖、CMake、Ninja、Arm GNU 工具链。Windows 脚本按 MSYS2 默认目录编写。

~~~sh
git clone https://github.com/peterpanstechland/RoboMon-BK-Pico.git
cd RoboMon-BK-Pico
git clone --depth 1 --branch release/v3.1.1.9 https://github.com/bekencorp/bk_avdk_smp.git ../bk_avdk_smp
git -C ../bk_avdk_smp rev-parse HEAD
~~~

核对 [SDK 提交](https://github.com/bekencorp/bk_avdk_smp/commit/c3b560f3b972db7bf3883edaffa3b49060a865cd) 为 `c3b560f3b972db7bf3883edaffa3b49060a865cd`。Git 检出会触发脚本的版本检查，解压包需自行比对。先用官方示例确认工具链能工作。

## 2 · 不接板也能跑的检查

小智字库生成需要 [Noto Sans SC 可变字体](https://fonts.google.com/noto/specimen/Noto+Sans+SC)。默认位置见下方 Windows 示例。其他系统先把 `XZ_CJK_FONT` 环境变量设成实际的可变 TTF 文件。Windows 终端确保 `gcc` 指向主机编译器。

~~~sh
python -X utf8 firmware/picocalc_bk7258/verify.py
python -X utf8 firmware/picocalc_bk7258/prepare.py ../bk_avdk_smp
python -m pip install Pillow
python -X utf8 firmware/xiaozhi_bk7258/verify.py ../bk_avdk_smp
~~~

第一个测试对照 CSV 和头文件检查 23 组底板映射与 10 条板内信号，再模拟电量计、开漏 I²C、显示和按键。第二条命令只生成自检工程。最后一个测试使用 SDK 的 cJSON 模拟收发、打断、断线及字幕，末尾应看到 `PASS 14 display states`。无需串口，也不会写 Flash。

## 3 · 理解双核工程并构建

[prepare.py](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/prepare.py) 从 `projects/spi_lcd_example` 生成独立的 `out/picocalc`。CP 保留启动和 UART0，把 P5 让给 AP 的 SPI1。AP 负责界面、外设和应用。脚本按本机 16 MiB PSRAM 调整 AP 堆。先核实启动日志，容量不同先改内存布局。修改源目录，重新生成会覆盖派生文件。

自检在已配置的 Linux SDK 环境可用 `python3 firmware/picocalc_bk7258/prepare.py ../bk_avdk_smp --build` 调用 make。下面是 Windows 的两个入口，按需选一条。替换工具链、字体和工作目录。给每个应用单独的构建目录。

~~~powershell
$env:PYTHONUTF8 = "1"
$env:XZ_CJK_FONT = "C:/Windows/Fonts/NotoSansSC-VF.ttf"
python firmware/picocalc_bk7258/build_windows.py ../bk_avdk_smp --toolchain C:/bk/arm/bin --work C:/bk/work-diag
python firmware/xiaozhi_bk7258/build.py ../bk_avdk_smp C:/bk/arm/bin C:/bk/work-xz
~~~

给小智命令末尾加 stage 可仅准备工程。脚本会生成 port.inc、ascii.inc、portal_page.inc 和中文字库。双麦和 PWM 驱动直接从 PicoCalc 目录编译。完整构建按 pre、apinit、ap、cpinit、cp、package 顺序执行，请检查分区表与链接映射，确认 aec_proc 来自 libaec_v3.a。

PC2 已用 Windows 和 Arm GNU 10.3-2021.10 完成双核编译与打包，一块 EVT R1 已完成应用分区下载、完整读回和启动检查。历史 LCD1 使用不同的工具链。不要混用旧版镜像和新版的烧录尺寸。

## 3.1 · 小智 PC2.1 蓝牙音箱扩展版

只有要用 F5 切换蓝牙音箱时才加 --bt。PC2 默认构建保留原分区。扩展版使用独立工作目录。

~~~powershell
python -X utf8 firmware/xiaozhi_bk7258/build.py ../bk_avdk_smp C:/bk/arm/bin C:/bk/work-xzbt --bt
~~~

| 区域 | 原版 PC2 | 扩展版 PC2.1 |
| --- | --- | --- |
| AP 物理范围，左闭右开 | 0x165000 到 0x286000 | 0x165000 到 0x30E000 |
| AP 完整读回长度 | 0x121000 | 0x1A9000 |
| OTA 暂存区 | 1428 KiB | 剩余 884 KiB，不能存放新包 |
| 用户区起点 | 0x3EB000 | 0x3EB000 |

**扩展版只允许 USB 更新。** 这块 EVT R1 沿用已验证的引导和通信核，它们仍保留原 OTA 位置记录。应用占用其中前 544 KiB。禁止调用旧版 OTA 写入功能。小智服务登记所用的 OTA 接口只负责获取连接信息。首次从 PC2 升级时完整备份应用和待扩展范围，核实 0x286000 至 0x30E000 之前全为 0xFF。若有数据，先停止。扩展版后续升级应核对既有扩展镜像，不能再按空白处理。不要跨设备套用本机布局。

同型号同布局且已核对引导和通信核时，使用构建产生的 package/pc21-usb-ap-0x165000.bin，从 0x165000 写入。重新读回 0x1A9000 字节，比较镜像及剩余未写区。回退前要同时恢复原应用和扩展前备份的 544 KiB。以下 0x121000 读回命令只适用于原版。

## 4 · 备份、写入和读回

1. 取下底板，拔掉 J11 电池。只用板上 USB-C 连接。按拔插变化找 CH340K，本机硬件 ID 为 `1A86:7522`。确认串口稳定，关闭占用它的终端。保存原启动日志、板号、分区表、完整备份和校验值到仓库外。
2. 空板或未知布局先核对模组容量、SDK 的下载说明、引导、CP 和 AP 分区。用对应下载工具加载同一构建的完整包，按包说明核对地址和范围，保留射频校准与配置区。布局不明或串口掉线时停止。不能把裸 `app.bin` 当成带 CRC 的物理分区。
3. **仅作已知布局的读回示例**。这块样机的 AP 区从 `0x165000` 开始，长度 `0x121000`，结束位置 `0x286000` 不包含在内。以下命令用匹配版本的工具，COMxx 换成本机串口。在空目录执行。它只读 AP，不能代替整机备份。

~~~text
bk_loader.exe read -p COMxx --reset_type 0 -g 160 -b 921600 -r -f backup.bin@0x165000-0x121000
~~~

4. 检查读出文件大小为 **1,183,744 字节**。Windows 可用 `Get-FileHash .\backup.bin -Algorithm SHA256` 核验实际文件。只有引导、CP、分区、打包 CRC 与对齐均匹配时，才考虑用下载工具的 `download` 模式在 AP 起点更新。保留旧 AP。禁止把 AP 局部包写到地址零。
5. 重读相同范围到另一个文件，逐字节核对写入段和未触及的尾段。断电重启，用 115200 8N1 无流控检查启动标记。若比对失败，保留前后文件，先排供电和线缆，再用同一布局的已验证备份恢复并重新比对。读回文件可能包含私密数据，不要上传。
