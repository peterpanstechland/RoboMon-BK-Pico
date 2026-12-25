# 05 · Audio, Bluetooth and Wi-Fi

[Home](index.md) · [Previous](picocalc.md) · [Next](xiaozhi.md) · [简体中文](../wireless.md)

This page describes the board diagnostics. For Bluetooth media on the internal speakers, use [XiaoZhi PC2.1 with F5](xiaozhi.md). The applications share a Bluetooth name and use different audio outputs.

**Board 2.5 · Audio R2**　[SDK guide (Chinese)](../../firmware/picocalc_bk7258/SDK.md) · [Mic probe map](../../firmware/picocalc_bk7258/MIC-Map.png) · [Bench notes (Chinese)](../../firmware/picocalc_bk7258/BENCH.md)

After F8, E measures both mics, Z sends silence, K checks two bursts and 1 or 2 selects a channel for replay. See the [key and command table](picocalc/board.md).

## Start with a J9 tone

Use the diagnostic app at 115200 8N1 without flow control. Send one line at a time. With power off connect one speaker between **J9.1 SPK_LOAD_P** and **J9.2 SPK_LOAD_N**. An 8 Ω, 1 W unit is a candidate for low-level tests. Both outputs are driven. Never ground either terminal or attach a grounded scope clip there. Use a suitable differential probe for output measurements.

~~~text
ap_cmd robo status
ap_cmd robo led
ap_cmd robo mic
ap_cmd robo vol 4
ap_cmd robo tone
~~~

Watch LED3. Speak near each port separately and compare both peak-to-peak readings. Listen for two 1 kHz tones of about 240 ms each. F8 then L, M or T runs the equivalent checks. If AUDIO BUSY appears, check and switch off speaker mode first. F3/F4 drive the carrier.

[Audio code](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/audio.c) maps transmit only. P6 is bit clock, P7 frame sync, P9 data and P29 NS4168 enable. U8 and both microphones share 3V3 without electrical isolation. If playback causes resets or noise, reduce volume. Compare TP2 transients at idle, during playback and during radio transmit. Worst-case current margin is unmeasured.

## Classic Bluetooth speaker

1. Read `ap_cmd robo status`. If `A:OFF`, issue `ap_cmd robo audio` or F8 then A. Select **RoboMon Audio** within two minutes.
2. Play a local clip. Board 2.5 resets J9 volume to 6 on a 0–25 scale. Start with phone media volume low and raise it gradually.
3. Read status again. `PAIR → LINK → PLAY` tracks pairing, connection and streaming. No packets suggests the phone audio route. Packets without decoded frames suggest SBC. With frames arriving inspect drops and PEAK, the highest absolute sample sent to I²S since the last query. Then check the amp and speaker.
4. The [sink](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/speaker.c) mixes stereo to mono. One peer is cached in RAM. Forget stale pairing on the phone after reset if necessary. Toggle the command again to turn the speaker off.

## BLE control

F10 or `ap_cmd robo ble` toggles **RoboMon Pico**. Enable this unauthenticated bench service only during a test. Service UUID is `72580001-e153-4bb2-af13-526f626f4d6e`. Replace the first eight digits with `72580002` for a 12-byte status read or `72580003` to write one byte, `00` for LED off or `01` for on.

| Bytes | Meaning |
| --- | --- |
| 0–1 | Version 1, LED state |
| 2 | Wi-Fi 0 off, 1 joining, 2 IP acquired, 3 failed |
| 3 | Speaker 0 off, 1 pairing, 2 linked, 3 playing, 4 error |
| 4 | Low two bits charger state, bit 2 alert, bits 3/4/5 communication error, waiting and invalid sample |
| 5 | Check this validity flag before consuming gauge data |
| 6–9 | Two little-endian 16-bit integers in mV and 0.01% |
| 10–11 | Hardware version 9, 5 |

On a Bluetooth-enabled computer install `bleak` and run `python firmware/picocalc_bk7258/tests/ble_check.py`. It reads the status, toggles the LED and attempts to restore it. Run near your own test unit only.

## Confirm a Wi-Fi lease

F9 scans and retains the twelve strongest distinct names. Select with arrows, press Enter, type a test passphrase and press Enter again. Esc cancels, D on the list disconnects. On a standalone board use `ap_cmd robo scan`, `ap_cmd robo join SSID PASSWORD`, `ap_cmd robo status` and `ap_cmd robo leave` in order. Replace placeholders on a temporary 2.4 GHz network. Disable terminal logging because commands can echo.

The sample once detected 42 networks. Bluetooth music ran alongside BLE. Record `W:UP`, a router lease and reconnect behavior separately when testing Wi-Fi. Scan counts say nothing about IP assignment or the voice service.
