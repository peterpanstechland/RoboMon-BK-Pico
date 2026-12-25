# 03 · Build, flash and recover

[Home](index.md) · [Previous](pinout.md) · [Next](picocalc.md) · [简体中文](../build.md)

**Board 2.5 · Audio R2**　[SDK guide (Chinese)](../../firmware/picocalc_bk7258/SDK.md) · [Mic probe map](../../firmware/picocalc_bk7258/MIC-Map.png) · [Bench notes (Chinese)](../../firmware/picocalc_bk7258/BENCH.md)

Use the original AP layout for `board`. Run [package_test.py](../../firmware/picocalc_bk7258/package_test.py) after building to check the partition table and CRC. See section 3.1 before rolling back from PC2.1.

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

PC2 uses a [Noto Sans SC variable font](https://fonts.google.com/noto/specimen/Noto+Sans+SC). Set `XZ_CJK_FONT` to the variable TTF if it differs from the Windows default below. Ensure `gcc` targets the host.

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

Append stage to prepare the application only. The script stages port.inc, ascii.inc, portal_page.inc and the Chinese font. PC2 compiles the PicoCalc ADC and PWM drivers directly. The full sequence is pre, apinit, ap, cpinit, cp and package. Check the partition table and confirm that aec_proc resolves from libaec_v3.a in the link map.

PC2 was built and packaged on Windows with Arm GNU 10.3-2021.10. One EVT R1 passed application programming, full readback and startup. Earlier LCD1 builds used a different toolchain. Determine the image length from the current package.

## 3.1 · Optional XiaoZhi PC2.1 Bluetooth speaker

Use --bt and a dedicated work directory to include F5 switching. The default PC2 build retains its original layout.

~~~powershell
python -X utf8 firmware/xiaozhi_bk7258/build.py ../bk_avdk_smp C:/bk/arm/bin C:/bk/work-xzbt --bt
~~~

| Region | PC2 | PC2.1 |
| --- | --- | --- |
| Physical AP, end exclusive | 0x165000 to 0x286000 | 0x165000 to 0x30E000 |
| Full readback length | 0x121000 | 0x1A9000 |
| OTA staging | 1428 KiB | 884 KiB remaining, insufficient for this bundle |
| First user byte | 0x3EB000 | 0x3EB000 |

**USB updates only.** The tested EVT R1 keeps its existing loader and communication firmware. Both still refer to the former OTA offset. PC2.1 uses its first 544 KiB. Never invoke legacy OTA writes. The XiaoZhi registration endpoint only supplies service details. Before the first upgrade, back up the application and extension and verify that every byte from 0x286000 up to but excluding 0x30E000 reads 0xFF. Stop if occupied. For subsequent updates verify against the current extended image. Verify each device layout independently.

For this verified hardware, loader and CP combination, the USB AP artifact is package/pc21-usb-ap-0x165000.bin. Write at 0x165000. Compare a complete 0x1A9000-byte readback against the written prefix and unchanged suffix. Rollback must restore the old application and the original 544 KiB extension backup. The 0x121000 example below is for the original layout only.

## 4 · Back up, program and verify

1. Disconnect the carrier and J11 battery. Connect only the board USB-C. Identify CH340K by unplugging and reconnecting. This sample reported `1A86:7522`. Confirm stability and close terminals. Keep a full backup, boot log, revision, partition map and hashes outside Git.
2. For a blank or unknown board verify capacity and the SDK download instructions for boot, CP and AP. Load the matching full package in the vendor tool. Confirm the ranges and preserve RF calibration and configuration. Stop on a disconnect or unknown layout. A raw `app.bin` lacks the physical CRC packaging.
3. **Read example for this layout only.** AP starts at `0x165000` and spans `0x121000` bytes, ending just before `0x286000`. Replace COMxx and use a matching loader in an empty directory. This reads AP alone. Keep a separate full backup.

~~~text
bk_loader.exe read -p COMxx --reset_type 0 -g 160 -b 921600 -r -f backup.bin@0x165000-0x121000
~~~

4. Expect **1,183,744 bytes**. Hash the actual output using `Get-FileHash .\backup.bin -Algorithm SHA256` on Windows. Only use the loader's `download` mode at the AP start after matching boot, CP, partitions, CRC and alignment. Never write a partial AP image at zero.
5. Read the entire range into a second file. Compare the written prefix with the input and untouched suffix with the backup byte for byte. Power cycle and watch 115200 8N1 with flow control off. On mismatch keep both reads, stabilize power and USB, then restore the verified same-layout backup and compare again. Keep dumps private.
