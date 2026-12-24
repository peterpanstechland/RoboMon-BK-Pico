# Build and first boot

[PicoCalc](../picocalc.md) · [简体中文](../../picocalc/start.md) · [Online guide](https://peterpanstechland.github.io/docs/projects/2026/bk-pico/picocalc/start)

**Choose `speaker` for the built-in speakers**, or `board` for battery status, storage and wireless diagnostics. They share the [pin map](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/hardware/Pinout.csv) and [carrier API](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/picocalc.h), but each application has its own key bindings.

| Target | At boot | First check |
| --- | --- | --- |
| `board`, default | Color bars and status page | Press A for a code, F1/F2 for lights. Inspect BIOS and BAT |
| `speaker` | `PICOCALC / SPEAKERS` with `SPK 1.3` | Lower the wheel, then try S, P and V |

## Build from a clean checkout

Use the [pinned SDK revision](https://github.com/bekencorp/bk_avdk_smp/commit/c3b560f3b972db7bf3883edaffa3b49060a865cd) with the [toolchain setup](https://wiki.lckfb.com/zh-hans/bk7258md/basic/programming-environment-setup.html). Host checks need Git, Python and a native GCC. For the target install SDK dependencies, CMake, Ninja and Arm GNU 10.3. On Windows use MSYS2 and short paths without spaces.

```sh
git clone https://github.com/peterpanstechland/RoboMon-BK-Pico.git
cd RoboMon-BK-Pico
git clone --depth 1 --branch release/v3.1.1.9 https://github.com/bekencorp/bk_avdk_smp.git ../bk_avdk_smp
python -X utf8 firmware/picocalc_bk7258/verify.py
python -X utf8 firmware/picocalc_bk7258/build_windows.py ../bk_avdk_smp --app speaker --toolchain C:/bk/arm/bin
```

Adjust the Windows toolchain path. Its default work directory is `out/speaker/native` with a `package` subdirectory. On Linux, after activating the SDK environment, run this from the repository root.

```sh
python3 firmware/picocalc_bk7258/prepare.py ../bk_avdk_smp --app speaker --build
```

Use `--app board` to select diagnostics. The two generated projects are `out/speaker/picocalc` and `out/picocalc`. Keep custom `--work` directories separate as well. Check the memory configuration if your module differs from the 16 MiB PSRAM unit tested here.

## Install and recover

1. Turn the carrier off. Remove BK Pico and leave J11 empty. Connect the BK USB-C data port. Follow [build and recovery](../build.md) to back up flash and check the module size, partition layout and package. Never use raw `app.bin` as a full flash image.
2. Verify the written area by readback. After USB loss, stabilize the connection and match the device to the backup before retrying. Disconnect USB before installation. Align physical pins 1 and 40 with GP0 and VBUS. Check antenna clearance.
3. Use only carrier power. Leave J9 empty for the speaker example. A persistent `WAIT FOR KEYBOARD` warrants a powered-off check of pins 9 and 10.
4. Restore only the matching backup with its original layout. Leave the factory STM32 firmware in place.

[Project generator](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/prepare.py) · [Windows build](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/build_windows.py) · [Host checks](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/verify.py)
