# 06 · XiaoZhi LCD1 and barge-in

[Home](index.md) · [Previous](wireless.md) · [Next](validation.md) · [简体中文](../xiaozhi.md)

## Start offline

Wait for `BK Pico / xz ready` and `LCD 320x320 FIRST FRAME`. First frame took about 1.46 seconds on the sample. Look for 离线待机 (offline idle). Press V and B and check the number at lower right, then F3 for J9. See [display.h](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/xiaozhi_bk7258/display.h).

| Key | Action |
| --- | --- |
| V / B | J9 down / up, default 8, range 0–25 |
| ↑ / ↓ | Screen backlight up / down |
| F2 | While disconnected, record three seconds and replay. Press again to cancel |
| F3 | Two tones while idle |
| F9 | While idle, open hotspot provisioning. The AP is `Xiaozhi-` plus the last two MAC bytes. On a phone open http://192.168.4.1 |
| F1 | Start when the service is ready. This board has no local wake word. After playback it keeps listening; F1 ends the uplink while listening |
| Esc | Cancel the current turn and local recording |

On a standalone board send these commands one at a time and let each operation finish.

~~~text
ap_cmd xz lcd
ap_cmd xz vol 8
ap_cmd xz tone
ap_cmd xz mic
ap_cmd xz check
~~~

Use `lcd` to inspect ERR, BIOS, KEYS, VOL and FRAMES. Compare both peak-to-peak levels with `mic`. For `check` speak for three seconds after SAY A SENTENCE. Stay quiet during the first replay and interrupt midway on a second run. `LOCAL / CUT` measures time from playback start. The local clip stays in RAM. For silence see [amplifier checks](wireless.md).

## How speech interrupts playback

The top-port microphones are about 41.5 mm apart. [capture.c](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/xiaozhi_bk7258/capture.c) registers callbacks via `bk_audio_osi_funcs_init` before VAD. Dual 16 kHz PCM delivers 320 samples per channel per 20 ms. AEC v3 references the previous scaled mono frame sent to J9. Alignment with the DMA playhead is uncalibrated. `dist=2` is an SDK setting, separate from the measured spacing.

1. [The gate](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/xiaozhi_bk7258/gate.h) ignores the first eight frames, 160 ms, to avoid startup triggers.
2. Require voice activity and post-AEC mean absolute level at least 180 for four consecutive frames, 80 ms. A missed frame resets the count.
3. [The session logic](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/xiaozhi_bk7258/voice.c) mutes audio, sends `abort` then a new `listen` with `mode` `auto`, and forwards the last 180 ms to preserve initial syllables. Normal playback returns to listening.

Keep distance, volume and speaker position fixed. Run ten silent replays and ten interrupted replays. Log false cuts, missed cuts and CUT times. Adjust `ap_cmd xz delay 16` first (16 samples ≈ 1 ms), then `ap_cmd xz gate 180`. Settings reset on reboot. MAX AVG is the largest frame mean absolute value. It cannot yield echo return loss enhancement. Repeat in the enclosure.

## Use a controlled server

Provisioning, activation and the session follow the open-source XiaoZhi flow. With no saved Wi-Fi, or if a saved network is still down after about 60 seconds, the board opens an open AP named `Xiaozhi-XXXX` (last two MAC bytes). The page is http://192.168.4.1 and DNS answers with that address. The phone submits the network name, passphrase and an optional OTA URL. An empty OTA URL uses `https://api.tenclass.net/xiaozhi/ota/`.

The board POSTs a version-2 description with `Device-Id`, a persisted UUID `Client-Id` and `Activation-Version: 1`. An activation code is shown on the panel and `{OTA}/activate` is repeated until HTTP 200. The session uses the WebSocket URL and token from that response, with `Authorization`, `Protocol-Version`, `Device-Id` and `Client-Id`. Hello reports on-device AEC. Listen mode is `auto`. A complete MQTT object selects MQTT 3.1.1 with AES-CTR Opus over UDP. Otherwise the session stays on WebSocket. A firmware URL is ignored; this image is not an ESP application. There is no local wake word, so the first turn is F1. F4 sets volume and barge-in (loose / standard / strict).

~~~text
ap_cmd xz config
ap_cmd xz talk
ap_cmd xz stop
~~~

`config` opens the hotspot again. Wait for `READY` before `talk`. Use `stop`, or allow about 700 ms of silence after speech. Uplink is capped at 15 seconds. A drop reconnects with the same OTA result.

Uplink Opus is mono at 16 kHz in 60 ms packets. Each downlink binary message is one Opus packet. A 24 kHz server rate is decoded and linearly resampled to 16 kHz. The UI paginates `stt` and `tts/sentence_start` messages. Simplified Chinese and basic Latin are supported, with question marks for missing glyphs. Host tests simulate captions, stop and interruption order. Live recognition, latency and enclosed performance remain unmeasured. The passphrase is stored only in on-board EasyFlash.
