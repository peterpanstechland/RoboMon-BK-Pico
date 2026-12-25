# 04 · PicoCalc

[Home](index.md) · [Previous](build.md) · [Next](wireless.md) · [简体中文](../picocalc.md)

**RoboMon BK Pico A9.5 EVT R1 × ClockworkPi PicoCalc V2.0**

[Board 2.5 diagnostics](picocalc/board.md) · [Probe map](../../firmware/picocalc_bk7258/MIC-Map.png) · [SDK guide (Chinese)](../../firmware/picocalc_bk7258/SDK.md) · [Bench notes (Chinese)](../../firmware/picocalc_bk7258/BENCH.md)

For sound without an external J9 speaker, [build the speaker example](picocalc/start.md). Look for `SPK 1.3`, then try S for silence, P for left and right, and V for both microphone takes. For BAT, SD or wireless use the default `board` diagnostics. Power down before inserting or removing the board.

[Driver source](https://github.com/peterpanstechland/RoboMon-BK-Pico/tree/main/firmware/picocalc_bk7258) · [Speaker example](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/examples/speaker/speaker_demo.c) · [40-pin reference](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/hardware/Pinout.csv)

## Find a driver

| Task | Entry point or check |
| --- | --- |
| [Build and first boot](picocalc/start.md) | `board` / `speaker` · SDK 3.1.1.9 |
| [Display and SPI](picocalc/display.md) | 320 × 320 · RGB565 → RGB666 |
| [Keyboard and lights](picocalc/keyboard.md) | `0x1F` · BIOS / DOWN / HOLD / UP |
| [Carrier and BK batteries](picocalc/battery.md) | BAT · CW2015 · BQ25185 |
| [Speakers and volume wheel](picocalc/speakers.md) | GP26 / GP27 · 16 kHz PCM · 40 kHz PWM |
| [Dual microphones](picocalc/microphones.md) | V · PLAY 1 / PLAY 2 · G VOICE |
| [microSD, external RAM and UART](picocalc/storage.md) | F5 · F6 · F7 |
| [Onboard I/O and wireless](picocalc/board.md) | LED · J9 · BLE · A2DP · Wi-Fi |

**Verification**  The unit displayed pixels, reported keys and BAT, and passed listening checks for both speakers, the wheel and both microphones. SPK 1.3 eliminated the extra sound at the end of each probe. Voice profile 2 was clear. The published driver split passed host tests and dual-core builds. It has not been flashed for another acoustic check. The F keys below apply to `board` diagnostics.

## Fit with power off

The port targets the [factory PicoCalc V2.0 carrier](https://github.com/clockworkpi/PicoCalc/blob/master/clockwork_Mainboard_V2.0_Schematic.pdf) and original STM32 firmware. Prepare the diagnostic app off the carrier first. Leave the keyboard MCU untouched.

Remove the original Pico. Align 1 with GP0, 40 with VBUS, 39 with VSYS and 38 with GND. Check the antenna, rear connector and underside clearance. Use carrier power alone with BK USB-C disconnected and J11 empty. Carrier J301.2 reaches pin 39. D1 sits between the BK charger and VSYS, leaving the carrier directly on VSYS. Avoid parallel supplies. See [receive-only logging](pinout.md).

## Run diagnostics in order

| Action | Expected | If it fails |
| --- | --- | --- |
| Inspect bars | Red, yellow, green, cyan, blue, magenta, white, black across the panel | Black suggests backlight or reset, white suggests commands, DC or CS, wrong colors suggest format |
| Tap and hold a key | DOWN, HOLD, UP and hex key code | Check P35/P36 and timing if BIOS is missing |
| F1, F2 | Cycle screen and keyboard lights | Compare readback with visible changes |
| F3, F4 | Carrier left 660 Hz, right 880 Hz for 85 ms each | Check wheel, jack detect and carrier amp. Leave headphones off during first tests |
| F5 | Initialize SD, read LBA 0 and verify CRC16 | Check P34 card detect and SPI. Read-only |
| F6 | Request RAM ID with `0x9F` and expect second byte `0x5D` | Software SPI timing matters. Capacity and writes remain untested |
| F7 | Send one line via carrier UART2 at 115200 8N1 | Check GP0/1. Programming uses UART0 |
| F8 → P | Warm up then transmit 12 synthetic frames. Esc returns | Keep the radio state constant |
| F8, F9, F10 | Board page, Wi-Fi list, BLE toggle | See [audio and wireless](wireless.md) |

## Display details

1. [The bus driver](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/bk_port.c) requests SPI1 mode 0 at 8 MHz. SCK/MOSI/MISO/CS map to P2/P4/P5/P3. DC uses P8 and reset P25. A completed write still needs a visual check.
2. [Initialization](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/picocalc.c) holds reset high 20 ms, low 30 ms and high 150 ms. It selects `0x3A=0x66` and `0x36=0x48`. Sleep out and display on each get 125 ms. RGB565 in memory becomes three bytes of RGB666 on the wire.
3. LCD1 compares two frames in a dedicated task. After the full first frame it combines changed horizontal bounds in eight-row strips and sends them via DMA. SPI uses the crystal to avoid disturbing the audio PLL. `FRAMES` can stay still on an idle screen.

## Keys and volume wheel

The STM32 responds at `0x1F` on open-drain software I²C over P35/P36. Write a register, **STOP, wait 16 ms, then read two bytes**. `0x01` reads BIOS, `0x09` returns state and code. States 0/1/2/3 mean idle, down, hold and up. For `0x0B` the second byte holds carrier percentage in bits 0–6 and charging in bit 7. Write lights with `0x85` and `0x8A`. Discard malformed responses.

SW501 is a dual analog potentiometer in the carrier GP26/27 audio path. The original wiring provides no quadrature count or keyboard report for its position. PC2 V/B changes digital volume for the carrier. Use V/B on the F8 page of Board 2.5 for J9.
