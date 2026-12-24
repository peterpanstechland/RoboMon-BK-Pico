# 07 · Bench notes and troubleshooting

[Home](index.md) · [Previous](xiaozhi.md) · [简体中文](../validation.md)

## Evidence from the first unit

| Area | Observed | Open questions |
| --- | --- | --- |
| USB and rails | CH340K enumerated, later writes, readback and boot succeeded | Cause of earlier disconnects and low voltage |
| Carrier | Stock keyboard and LCD worked, V/B changed the LCD1 number | Other revisions and third-party displays |
| J9 and radio | Tones and phone music audible, concurrent BLE, 42 Wi-Fi networks detected | Peak load, reconnect endurance and live speech |
| LCD1 | BIOS `0x16`, first frame around 1.46 s, ERR 0 at update 131 | Panel refresh and pixel readback |
| XiaoZhi PC2.1 | Full 1700 KiB readback. F5 paired with a phone, the decoded frame count advanced and playback was audible on the carrier. Both microphones replayed clearly after exit and F5 reopened speaker mode | Sustained drop rate, acoustic measurements and live HE negotiation |
| XiaoZhi PC2 | AP readback, LCD transfer, 30 simultaneous ADC and silent playback frames, Wi-Fi scan, left and right audible, two clear F2 replays, F4 controls | Provisioning, live sessions and acoustic interruption |
| Host regression | Mappings, buses, gauge, captions, interruption logic and 14 UI states passed | Acoustic false cuts and gauge accuracy |
| Assembly | Connections reviewed and two PCB checks run | Battery qualification, heat, droop and production yield |

## A real low-voltage fault

On USB-C alone the first unit showed about 5.1 V at F1 and C30, about 0.1 V at C32 and, on another reading, 0.2 V at D1.2. A power-off reading of 2.5 MΩ ruled out obvious low resistance at that particular point only.

Start **between U4 input and SYS_CHG**. C32.1 and D1.2 share a net. Power down and inspect orientation, exposed ground, pins 1 and 10 and the programming components. Check loading on both sides. No failed component was conclusively identified. Never bridge U4, D1 or the fuse.

| Symptom | Next check |
| --- | --- |
| Port absent or intermittent | Try a known data cable and direct port. Check anchors and contacts on both orientations. Suspend writes until stable |
| Port present, no boot text | Check 39 and 36 against 38, then TP4, TP6 and 115200 8N1. Close other terminals |
| LCD reports success but stays white | Check orientation, reset, P8, CS and light. Disable default I²S RX mapping |
| Audio at the wrong output | Diagnostic F3/F4 drives the carrier, F8 then T drives J9. PC2 F3 tests left then right on the carrier |
| VAD fails on startup | Check callback registration and AEC v3 linkage, then run host regression |
| Network up but no session | Check IP, server reachability, hello and READY before inspecting audio |

## Measure the workload you care about

Diagnostics F8 then P centers 320 × 200 on 320 × 320 and sends 192,000 pixel bytes per frame. At an assumed 8 MHz SPI clock, pixels alone take 192 ms, an ideal ceiling near 5.21 FPS. This is arithmetic. Record measured SPI speed, interval, frame difference and radio state for real comparisons.

A historical high-speed display experiment used a separate program. DOOM E1M1 measured 4.27 FPS in R2 and about 20.47 FPS across 1,360 frames including a short silent interval in R3.3. The play paths differed. Avoid a strict speedup claim. Only the method and measurements are included here.

| Short comparison at the same start | Frame difference | Interval | Mean |
| --- | --- | --- | --- |
| Music and effects | 195 − 33 | 7.887 s | 20.54 FPS |
| Muted, I²S still sending zeroes | 395 − 234 | 7.818 s | 20.59 FPS |

The difference was about 0.05 FPS across these short windows. Muting kept part of the audio path active. R3.3 corrected pitch with 48 kHz output and linear interpolation, advancing the 11,025 Hz source by 147/640 of a sample per output frame. LCD1 counts completed updates with changed content only. Keep the three metrics separate.

## Suggested issue report

Copy one row. Remove credentials, identifiers, recordings and raw dumps before sharing.

| Board / commit | Single supply | 40 / 39 / 36 to GND | App and actions | Expected and observed | Repeats |
| --- | --- | --- | --- | --- | --- |
| A9.5 EVT R1 / ... | ... | ... | ... | ... | ... |
