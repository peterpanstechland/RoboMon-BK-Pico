# 03 · 构建、下载与恢复

[目录](index.md) · [上一章](pinout.md) · [下一章](picocalc.md) · [English](en/build.md)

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

给小智命令末尾加 `stage` 可仅准备工程和字库。[build.py](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/xiaozhi_bk7258/build.py) 还会按函数边界提取板级收发、总线和字形代码。重命名函数后检查生成的 `port.inc`、`rx.inc` 和 `ascii.inc`。完整构建依次经过 pre、apinit、ap、cpinit、cp、package。检查工作目录的 `package/build_summary.txt`、分区表和链接映射，确认 `aec_proc` 来自 `libaec_v3.a`。

**复现边界**。Windows 脚本以 Arm GNU 10.3-2021.10 为起点。历史实机 LCD1 使用 GCC 13.3 和本地构建调整，涉及 rfft 汇编的 Thumb 函数标记、`interrupt.c` 的 `-mgeneral-regs-only`、警告选项和 Windows 文件工具。本次公开版验证到工程生成和主机测试。尚未在全新环境完成交叉编译、打包及上板，不保证直接得到历史镜像。

## 4 · 备份、写入和读回

1. 取下底板，拔掉 J11 电池。只用板上 USB-C 连接。按拔插变化找 CH340K，本机硬件 ID 为 `1A86:7522`。确认串口稳定，关闭占用它的终端。保存原启动日志、板号、分区表、完整备份和校验值到仓库外。
2. 空板或未知布局先核对模组容量、SDK 的下载说明、引导、CP 和 AP 分区。用对应下载工具加载同一构建的完整包，按包说明核对地址和范围，保留射频校准与配置区。布局不明或串口掉线时停止。不能把裸 `app.bin` 当成带 CRC 的物理分区。
3. **仅作已知布局的读回示例**。这块样机的 AP 区从 `0x165000` 开始，长度 `0x121000`，结束位置 `0x286000` 不包含在内。以下命令用匹配版本的工具，COMxx 换成本机串口。在空目录执行。它只读 AP，不能代替整机备份。

~~~text
bk_loader.exe read -p COMxx --reset_type 0 -g 160 -b 921600 -r -f backup.bin@0x165000-0x121000
~~~

4. 检查读出文件大小为 **1,183,744 字节**。Windows 可用 `Get-FileHash .\backup.bin -Algorithm SHA256` 核验实际文件。只有引导、CP、分区、打包 CRC 与对齐均匹配时，才考虑用下载工具的 `download` 模式在 AP 起点更新。保留旧 AP。禁止把 AP 局部包写到地址零。
5. 重读相同范围到另一个文件，逐字节核对写入段和未触及的尾段。断电重启，用 115200 8N1 无流控检查启动标记。若比对失败，保留前后文件，先排供电和线缆，再用同一布局的已验证备份恢复并重新比对。读回文件可能包含私密数据，不要上传。
