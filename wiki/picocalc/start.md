# 构建与首次上电

[PicoCalc](../picocalc.md) · [English](../en/picocalc/start.md) · [在线阅读](https://peterpanstechland.github.io/zh-Hans/docs/projects/2026/bk-pico/picocalc/start)

同一块 BK Pico 可以运行两套独立的 PicoCalc 示例。**想听到内置喇叭，选 `speaker`**。想检查底板电量、SD 卡或无线连接，选 `board`。两者使用相同的 [引脚表](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/hardware/Pinout.csv) 和 [底板接口](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/picocalc.h)，按键含义不同。

| 构建目标 | 上电后 | 第一次操作 |
| --- | --- | --- |
| `board`，默认 | 彩条和状态页 | 按 A 看键码，F1/F2 调背光，查看 BIOS 和 BAT |
| `speaker` | `PICOCALC / SPEAKERS`，底部 `SPK 1.3` | 低音量按 S、P，最后按 V 录音 |

## 从干净目录构建

使用 [Beken SDK 固定提交](https://github.com/bekencorp/bk_avdk_smp/commit/c3b560f3b972db7bf3883edaffa3b49060a865cd) 和 [立创环境说明](https://wiki.lckfb.com/zh-hans/bk7258md/basic/programming-environment-setup.html)。需要 Git、Python、主机 GCC。交叉编译还需 SDK 依赖、CMake、Ninja 和 Arm GNU 10.3。Windows 使用无空格短路径和 MSYS2。先从仓库根目录运行主机检查。

```sh
git clone https://github.com/peterpanstechland/RoboMon-BK-Pico.git
cd RoboMon-BK-Pico
git clone --depth 1 --branch release/v3.1.1.9 https://github.com/bekencorp/bk_avdk_smp.git ../bk_avdk_smp
python -X utf8 firmware/picocalc_bk7258/verify.py
python -X utf8 firmware/picocalc_bk7258/build_windows.py ../bk_avdk_smp --app speaker --toolchain C:/bk/arm/bin
```

替换 Windows 示例中的工具链路径。Windows 的默认工作目录是 `out/speaker/native`，打包结果在它的 `package` 目录。Linux 在配置好 SDK 环境后使用下面的命令。

```sh
python3 firmware/picocalc_bk7258/prepare.py ../bk_avdk_smp --app speaker --build
```

要构建自检版，把 `--app speaker` 换成 `--app board`。分别生成 `out/speaker/picocalc` 和 `out/picocalc`，自定义 `--work` 时也要分开。工程按本机 16 MiB PSRAM 布局准备，其他模组先核对内存。

## 安装与回退

1. 关闭底板，取下 BK 板，J11 留空。用 BK USB-C 数据线连接下载串口。按[构建与恢复](../build.md)备份当前分区，核对模组容量、分区表和下载包。不要把裸 `app.bin` 当成全片镜像。
2. 下载完成后读回核验。USB 掉线应先恢复稳定连接，确认设备与备份匹配再重试。断开 USB，关机对齐 1 脚 GP0、40 脚 VBUS，检查板长和天线净空。
3. 仅由 PicoCalc 供电。内置喇叭示例不接 J9。显示 `WAIT FOR KEYBOARD` 时等控制器重试；持续不恢复就断电检查 9、10 脚。
4. 回退时使用本机备份及其原始布局。更换应用会改变快捷键。无需改写底板 STM32。

[构建脚本](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/prepare.py) · [Windows 入口](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/build_windows.py) · [主机测试](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/verify.py)
