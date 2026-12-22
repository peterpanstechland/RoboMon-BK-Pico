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
| F1 | Start when ready, finish sending when listening, stop when waiting or playing |
| Esc | Cancel the turn or local recording |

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
3. [The session logic](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/xiaozhi_bk7258/voice.c) mutes audio, sends `abort` then a new `listen` and forwards the last 180 ms to preserve initial syllables. Start the next turn manually after normal playback.

Keep distance, volume and speaker position fixed. Run ten silent replays and ten interrupted replays. Log false cuts, missed cuts and CUT times. Adjust `ap_cmd xz delay 16` first (16 samples ≈ 1 ms), then `ap_cmd xz gate 180`. Settings reset on reboot. MAX AVG is the largest frame mean absolute value. It cannot yield echo return loss enhancement. Repeat in the enclosure.

## Use a controlled server

This experimental XiaoZhi WebSocket v1 client supports plaintext unauthenticated `ws://` on an isolated trusted LAN. The handshake sends MAC-derived identifiers. Audio and captions cross that link. Use a temporary network and your own server. Avoid public endpoints, private speech and public logs. Official OTA activation, WSS, wake word and on-screen provisioning are absent.

~~~text
ap_cmd xz wifi SSID PASSWORD
ap_cmd xz ws ws://192.0.2.10:8000/xiaozhi/v1/
ap_cmd xz talk
ap_cmd xz stop
~~~

Replace the network, temporary password, documentation-only address and port. Wait for an IP before `ws` and READY before `talk`. Use `stop` or allow about 700 ms of silence after speech. Uplink is capped at 15 seconds. Reissue `ws` after disconnect.

Uplink Opus is mono at 16 kHz in 60 ms packets. Downlink expects one Opus packet per binary message in multiples of 20 ms decoded at 16 kHz. The UI paginates `stt` and `tts/sentence_start` messages. Simplified Chinese and basic Latin are supported, with question marks for missing glyphs. Host tests simulate captions, stop and interruption order. Live recognition, latency and enclosed performance remain unmeasured.
