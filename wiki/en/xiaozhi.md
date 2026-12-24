# 06 · XiaoZhi PC2 on PicoCalc

[Home](index.md) · [Previous](wireless.md) · [Next](validation.md) · [简体中文](../xiaozhi.md) · [Sources](../../firmware/xiaozhi_bk7258/)

PC2 uses both differential microphones on the A9.5 EVT R1 and both speakers on the original PicoCalc V2.0. J9 stays muted. See the [build and recovery notes](build.md). Turn power off before fitting the board. Disconnect BK USB-C, J11, J9 and headphones. Use only the carrier supply during use.

![Home](../../assets/xz-pc2-home.png) ![Settings](../../assets/xz-pc2-settings.png)

These 320 × 320 previews use the device renderer with example values. The device interface is in Simplified Chinese.

## Start offline

| Key | Action |
| --- | --- |
| F3 | Turn the wheel down, test left then right and adjust the analog wheel |
| F2 | Wait for 本地录音, talk for three seconds, then listen to CH1 and CH2 in order on both speakers. F2 or Esc cancels. Local clips stay in RAM and are cleared after use |
| V / B | Digital volume 0–25, default 12. The physical wheel adds independent analog attenuation |
| Up / Down | Adjust display light on the home page |
| F4 | Up/down selects, left/right adjusts. Enter opens network settings. F4 or Esc returns |
| F9 | Network options. Opening the menu preserves the current link |
| F1 | Start a conversation when ready. Press again while listening to finish input, or during playback to stop. Esc aborts |

F4 controls volume, local voice enhancement (default 2 of 3), interruption sensitivity (sensitive, normal, strict, off), continuous conversation, LCD light (16–240), keyboard light (0–240) and Wi-Fi. An existing interruption setting carries forward. Allow about 1.5 seconds of idle time for EasyFlash to save changes.

## Provision Wi-Fi

![Network setup](../../assets/xz-pc2-wifi.png) ![Scan](../../assets/xz-pc2-list.png)

The initial upgrade waits for local confirmation before reusing legacy credentials. A successful selection enables reconnect on further boots. Select an option with the arrow keys and Enter.

1. **Scan** shows up to 24 nearby 2.4 GHz networks ordered by signal strength. F5 refreshes. Enter selects a name. Type the masked password, Backspace edits, Enter submits and Esc cancels. Inactive editing expires after 90 seconds.
2. **Hidden network** accepts a printable ASCII name and password. Leave the password blank for an open network. Select non-ASCII names from the scan or use a phone.
3. **Phone setup** starts a single-client WPA2 hotspot for up to 180 seconds. Use the name and random 12-character password on screen. Open http://192.168.4.1 on the phone. Submission acknowledges receipt. The AP closes before the device attempts to join the target network. Check the PicoCalc for the IP result. Esc closes the AP.
4. **Reconnect** uses the last successful profile. A join waits up to 20 seconds. A dropped link gets up to three retries. The unit stays offline after failure.
5. **Forget** requires a second Enter. This clears the saved network and associated service URL while keeping the client identity and preferences.

Starting a scan, phone setup or network switch disconnects the prior session. A replacement profile is saved only after an IP is acquired. Treat flash dumps, credentials and activation codes as private. Keyboard entry keeps the saved service URL. The phone page accepts a trusted HTTPS OTA address. Leaving that field blank selects the default service.

## Online conversation

After obtaining an IP, press Enter to return. Follow any activation prompt on the device. Wait for 小智就绪 before F1. Speech ends after around 700 ms of silence following detected speech, or manually with F1. Continuous mode listens again after a reply. Esc ends the conversation. There is no local wake word.

The default endpoint is https://api.tenclass.net/xiaozhi/ota/ . Registration submits device identifiers, application details, SSID, IP and radio status. Online sessions send encoded voice. The server supplies MQTT/UDP or WebSocket parameters. The application ignores remote firmware downloads.

- [Audio](../../firmware/xiaozhi_bk7258/capture.c) processes two 16 kHz ADC channels in 20 ms frames. AEC v3 uses recent PWM compare history including digital volume and gaps. Analog wheel position is outside that reference. Tune delay with the actual assembly.
- [Voice](../../firmware/xiaozhi_bk7258/voice.c) sends 60 ms mono Opus packets. A 24 kHz reply is resampled to 16 kHz. GP26/27 use P22/23 and a 40 kHz carrier. Normal interruption has 160 ms grace, four qualifying frames and up to 180 ms pre-roll.
- [Network policy](../../firmware/xiaozhi_bk7258/network.h) runs on the voice task. The LCD uses a status snapshot. The [phone page](../../firmware/xiaozhi_bk7258/portal.html) is embedded during staging.
- [Host tests](../../firmware/xiaozhi_bk7258/verify.py) exercise session events, settings, retries, error cases, 14 base screen states and nine additional frames. One PC2 sample passed AP readback, silent concurrent capture and streaming, left/right driver calls and a station scan. On the assembled carrier, F3 sounded on each side, both F2 recordings were intelligible and F4 controls worked. Real credentials, DHCP, activation, recognition and acoustic interruption remain to be verified.

On a standalone BK USB connection, use these commands individually. The offline pipe test discards captured frames and outputs digital zero. Scanning disconnects the current station.

~~~text
ap_cmd xz status
ap_cmd xz lcd
ap_cmd xz pipe
ap_cmd xz tone
ap_cmd xz scan
ap_cmd xz leave
~~~
