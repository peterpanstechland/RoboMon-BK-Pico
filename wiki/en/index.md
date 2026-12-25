# RoboMon BK Pico developer guide

[简体中文](../index.md)

**RoboMon BK Pico · A9.5 EVT R1** combines a BK7258 module, two microphones, a digital amplifier and a single-cell power path on a 21 × 72 mm board. Two rows of holes follow the Pico header positions. Plug it into a ClockworkPi PicoCalc to reuse the factory keyboard and 320 × 320 panel. The speaker example uses the built-in pair and volume wheel. J9 is available for an external speaker.

[Board 2.5 diagnostics](picocalc/board.md) · [Probe map](../../firmware/picocalc_bk7258/MIC-Map.png) · [SDK guide (Chinese)](../../firmware/picocalc_bk7258/SDK.md) · [Bench notes (Chinese)](../../firmware/picocalc_bk7258/BENCH.md)

**[PicoCalc drivers](picocalc.md)** · [Quick start](picocalc/start.md) · [Display](picocalc/display.md) · [Keys](picocalc/keyboard.md) · [Battery](picocalc/battery.md) · [Speakers](picocalc/speakers.md) · [Mics](picocalc/microphones.md)

![Offline home screen](../../assets/xz-pc2-home.png) ![Settings example](../../assets/xz-pc2-settings.png)

PC2 desktop renders use sample values. F2 replays both microphones, F3 tests carrier speakers, F4 opens settings and F9 opens Wi-Fi setup.

## Pick a starting point

| Equipment | Route | What to look for |
| --- | --- | --- |
| Fresh assembly | [First power](hardware.md) → [pin diagram](pinout.md) | VSYS present, stable 3V3 and boot output |
| Computer only | [SDK and host tests](build.md) | Mapping, buses, gauge and 14 UI states pass |
| Factory PicoCalc | [Carrier diagnostics](picocalc.md) → [audio and radio](wireless.md) | Check color bars, key codes, BAT and the built-in speakers |
| Voice terminal | [XiaoZhi PC2](xiaozhi.md) → [bench checks](validation.md) | Start with local playback, then try a controlled server |

## Choose one application

The **speaker example** accepts `ap_cmd spk`. P tests each side, V replays both microphone takes and the wheel adjusts analog volume.

The **diagnostic app** accepts `ap_cmd robo`. It exercises carrier peripherals, Wi-Fi, a BLE status service and a Classic Bluetooth speaker. **XiaoZhi PC2** accepts `ap_cmd xz`. It reuses the buses and audio code, disables Bluetooth on the application CPU and adds a Chinese UI, dual-mic capture and voice sessions. Build them separately. Keep a restorable backup before switching.

Use one supply for initial tests. Check orientation, header height, antenna clearance and tail length first. The shared hole pattern does not establish enclosure, electrical or binary compatibility with a Raspberry Pi Pico.

## Downloads

[Source](https://github.com/peterpanstechland/RoboMon-BK-Pico) · [Header CSV](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/hardware/Pinout.csv) · [Probe CSV](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/hardware/TestPoints.csv) · [Module pad map](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/Module.csv)

Evidence covers one engineering sample. Battery qualification, thermals, production repeatability, enclosed acoustics and live conversations remain open. Obtain the SDK separately. Our software uses [MIT](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/LICENSE). See the [OFL notice](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/xiaozhi_bk7258/FONT-LICENSE.txt) for the font.

## Chapters

- [01 · Hardware and first power](hardware.md) · Trace the power path and identify the battery, carrier supply and speaker connections.
- [02 · 40 pins and 11 test points](pinout.md) · Cross-reference physical pins, Pico names, BK GPIOs and probe coordinates.
- [03 · Build, flash and recover](build.md) · Pin the SDK, run host tests, distinguish full and application images and verify readback.
- [04 · PicoCalc](picocalc.md) · Check SPI and I²C with color bars and key events, then test storage and audio.
- [05 · Audio, Bluetooth and Wi-Fi](wireless.md) · Follow the signal from a local tone to phone audio, read GATT status and test Wi-Fi.
- [06 · XiaoZhi PC2 on PicoCalc](xiaozhi.md) · Exercise offline playback, captions, echo cancellation, speech gating and the LAN protocol.
- [07 · Bench notes and troubleshooting](validation.md) · First-board power faults, display measurements, audio clocks and a retest checklist.
