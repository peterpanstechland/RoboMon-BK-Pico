# Onboard I/O and wireless

[PicoCalc](../picocalc.md) · [简体中文](../../picocalc/board.md) · [Online guide](https://peterpanstechland.github.io/docs/projects/2026/bk-pico/picocalc/board)

Use the `board` diagnostics for these checks. Wireless and J9 belong to the BK board. The `speaker` example registers only the `spk` command group and holds the J9 amplifier off. XiaoZhi PC2 also uses the carrier speakers. A2DP in these diagnostics uses J9. The [PC2.1 F5 speaker](../xiaozhi.md) routes A2DP to the carrier.

## Board 2.5 · Check input and output separately

Press F8 in the diagnostic application. Start at low volume. Playback uses an external speaker on J9. If XiaoZhi is already installed, use F2 to check both microphones on the internal speakers without reflashing.

| Key | Serial command | Observation |
| --- | --- | --- |
| H | `ap_cmd robo health` | LCD, keyboard, battery, PSRAM, SD and external RAM |
| E | `ap_cmd robo levels` | Three seconds of RMS and peak levels with the amp disabled |
| Z | `ap_cmd robo zero` | Compare noise with J9 enabled and digital silence |
| K | `ap_cmd robo probe` | Compare two bursts with the background before and after |
| 1 / 2 | `ap_cmd robo mic1` / `ap_cmd robo mic2` | Record for three seconds and replay the selected channel |
| R / Esc | `ap_cmd robo record` / `ap_cmd robo stop` | Choose one channel automatically or cancel |

[Capture and counters](../../../firmware/picocalc_bk7258/ap/diagnostic.c) · [Serial tests](../../../firmware/picocalc_bk7258/tests/bench_audio.py) · [Near-field comparison](../../../firmware/picocalc_bk7258/tests/mic_pair.py)

Both channels replayed intelligible speech after both microphones were replaced. The archived counters document the earlier fault. Verify channel order with a separate source at each port. Use [the original partition layout](../build.md) for Board 2.5. A PC2.1 build with `--bt` requires its own rollback process.

[SDK guide (Chinese)](../../../firmware/picocalc_bk7258/SDK.md) · [Mic probe map](../../../firmware/picocalc_bk7258/MIC-Map.png) · [Bench notes (Chinese)](../../../firmware/picocalc_bk7258/BENCH.md)

## Other checks

| Feature | Action | Source |
| --- | --- | --- |
| Status and LED3 | `ap_cmd robo status`, `ap_cmd robo led` on P37 | [board.c](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/board.c) |
| Dual microphone level | `ap_cmd robo mic`, look for a response to speech | [audio.c](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/audio.c) |
| J9 digital amp | Start low with `ap_cmd robo vol 4` and `ap_cmd robo tone` | [I²S output](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/audio.c) |
| Wi-Fi | F9 scans. Select a network and verify an IP address | [radio.c](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/radio.c) |
| BLE | F10 toggles advertising. Read status from RoboMon Pico | [ble.c](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/ble.c) |
| Classic Bluetooth | F8 then A. Pair with RoboMon Audio and test from a phone | [speaker.c](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/speaker.c) |

## Separate the two outputs

J9 uses P6 BCLK, P7 LRCK, P9 DOUT and P29 amplifier control. Keep P8 for LCD. J9 requires an external speaker. The carrier wheel affects GP26/GP27 only. In the source tree `speaker.c` implements Bluetooth audio, while `pc_speaker.c` drives carrier PWM.

## Verification order

Check LED and power first. Verify audio, BLE and Wi-Fi separately before trying them together. Finding an access point proves scanning only. Confirm association and an assigned address. Disable the local BLE test service when finished. Keep network credentials out of source and logs.

[Wireless commands and packets](../wireless.md) · [XiaoZhi client](../xiaozhi.md) · [Board tests](../validation.md)
