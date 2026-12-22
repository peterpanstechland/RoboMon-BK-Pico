# 03 · Build, flash and recover

[Home](index.md) · [Previous](pinout.md) · [Next](picocalc.md) · [简体中文](../build.md)

## 1 · Pin the SDK

Follow the [development environment guide](https://wiki.lckfb.com/zh-hans/bk7258md/basic/programming-environment-setup.html). Work in a short path without spaces. Start with Git, Python 3.11 in a virtual environment and native GCC. Target builds also need SDK Python dependencies, CMake, Ninja and Arm GNU tools. The Windows script assumes standard MSYS2 paths.

~~~sh
git clone https://github.com/peterpanstechland/RoboMon-BK-Pico.git
cd RoboMon-BK-Pico
git clone --depth 1 --branch release/v3.1.1.9 https://github.com/bekencorp/bk_avdk_smp.git ../bk_avdk_smp
git -C ../bk_avdk_smp rev-parse HEAD
~~~

Expect [SDK revision](https://github.com/bekencorp/bk_avdk_smp/commit/c3b560f3b972db7bf3883edaffa3b49060a865cd) `c3b560f3b972db7bf3883edaffa3b49060a865cd`. The script checks a Git checkout. Verify archives manually. Build a stock example before diagnosing project issues.

## 2 · Check the port without a board

LCD1 uses a [Noto Sans SC variable font](https://fonts.google.com/noto/specimen/Noto+Sans+SC). Set `XZ_CJK_FONT` to the variable TTF if it differs from the Windows default below. Ensure `gcc` targets the host.

~~~sh
python -X utf8 firmware/picocalc_bk7258/verify.py
python -X utf8 firmware/picocalc_bk7258/prepare.py ../bk_avdk_smp
python -m pip install Pillow
python -X utf8 firmware/xiaozhi_bk7258/verify.py ../bk_avdk_smp
~~~

The first test checks 23 carrier mappings and ten internal signals against the CSVs and headers, then simulates the gauge, open-drain bus, screen and keys. The second command stages diagnostics. The last test uses SDK cJSON to simulate speech, interruptions, disconnects and captions. Look for `PASS 14 display states`. These tests never touch flash.

## 3 · Build the two-core project

[prepare.py](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/prepare.py) creates `out/picocalc` from `projects/spi_lcd_example`. CP owns startup and UART0 and releases P5 to AP SPI1. AP runs UI, peripherals and the application. The generated heap assumes the 16 MiB PSRAM reported by this unit. Verify capacity before use. Edit source files outside the regenerated tree.

In a configured Linux SDK environment, `python3 firmware/picocalc_bk7258/prepare.py ../bk_avdk_smp --build` invokes make for diagnostics. On Windows select one entry below. Adjust paths and keep separate build directories.

~~~powershell
$env:PYTHONUTF8 = "1"
$env:XZ_CJK_FONT = "C:/Windows/Fonts/NotoSansSC-VF.ttf"
python firmware/picocalc_bk7258/build_windows.py ../bk_avdk_smp --toolchain C:/bk/arm/bin --work C:/bk/work-diag
python firmware/xiaozhi_bk7258/build.py ../bk_avdk_smp C:/bk/arm/bin C:/bk/work-xz
~~~

Append `stage` to the LCD1 command for project and font preparation alone. [build.py](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/xiaozhi_bk7258/build.py) extracts bus, audio and glyph code using function boundaries. Review generated `port.inc`, `rx.inc` and `ascii.inc` after renames. The full sequence is pre, apinit, ap, cpinit, cp, package. Review `package/build_summary.txt`, the partition map and the linker map. Resolve `aec_proc` from `libaec_v3.a`.

**Reproduction status.** The Windows scripts target Arm GNU 10.3-2021.10. The earlier running LCD1 build used GCC 13.3 with local fixes for Thumb function types in rfft, `-mgeneral-regs-only` on `interrupt.c`, warning flags and Windows file utilities. This publication was checked through project generation and host tests. A clean cross-build, packaging and hardware run of this export remain outstanding.

## 4 · Back up, program and verify

1. Disconnect the carrier and J11 battery. Connect only the board USB-C. Identify CH340K by unplugging and reconnecting. This sample reported `1A86:7522`. Confirm stability and close terminals. Keep a full backup, boot log, revision, partition map and hashes outside Git.
2. For a blank or unknown board verify capacity and the SDK download instructions for boot, CP and AP. Load the matching full package in the vendor tool. Confirm the ranges and preserve RF calibration and configuration. Stop on a disconnect or unknown layout. A raw `app.bin` lacks the physical CRC packaging.
3. **Read example for this layout only.** AP starts at `0x165000` and spans `0x121000` bytes, ending just before `0x286000`. Replace COMxx and use a matching loader in an empty directory. This reads AP alone. Keep a separate full backup.

~~~text
bk_loader.exe read -p COMxx --reset_type 0 -g 160 -b 921600 -r -f backup.bin@0x165000-0x121000
~~~

4. Expect **1,183,744 bytes**. Hash the actual output using `Get-FileHash .\backup.bin -Algorithm SHA256` on Windows. Only use the loader's `download` mode at the AP start after matching boot, CP, partitions, CRC and alignment. Never write a partial AP image at zero.
5. Read the entire range into a second file. Compare the written prefix with the input and untouched suffix with the backup byte for byte. Power cycle and watch 115200 8N1 with flow control off. On mismatch keep both reads, stabilize power and USB, then restore the verified same-layout backup and compare again. Keep dumps private.
