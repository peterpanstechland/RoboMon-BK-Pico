# 06 · XiaoZhi PC2 on PicoCalc

[Home](index.md) · [Previous](wireless.md) · [Next](validation.md) · [简体中文](../xiaozhi.md) · [Sources](../../firmware/xiaozhi_bk7258/)

PC2 uses both differential microphones on the A9.5 EVT R1 and both speakers on the original PicoCalc V2.0. J9 stays muted. See the [build and recovery notes](build.md). Turn power off before fitting the board. Disconnect BK USB-C, J11, J9 and headphones. Use only the carrier supply during use.

![Home](../../assets/xz-pc2-home.png) ![Settings](../../assets/xz-pc2-settings.png)

These 320 × 320 previews use the device renderer with example values. The device interface is in Simplified Chinese.

## TURN 19 · Expressions during replies

![Ready, listening, thinking and six response expressions](../../assets/xz-turn19-faces.png)

Press **F1** to start a conversation. Mint eyes indicate listening. The left and right meters show the respective microphone levels. A purple question mark indicates a pending reply. During playback the server can change the eyes, color and decorations. The side meters and jaw lights follow decoded audio peaks. A new turn, an interruption or closing the session clears the previous expression. The preview uses synthetic captions and readings.

### Integration and diagnostics

- The [XiaoZhi protocol](https://github.com/78/xiaozhi-esp32/blob/main/docs/websocket.md) supplies an `emotion` field in an `llm` message. For example, `{"type":"llm","emotion":"happy"}` gives the active reply gold smiling eyes. The client also accepts `emotion` on `tts` events named `start` or `sentence_start`.
- A single supported emoji in `llm.text` can serve as a fallback. Transcripts and normal captions never drive the expression. A reply without an expression uses the default cyan eyes. The available tags depend on the server.
- Serial diagnostics report `FACE RX n` on receipt and `FACE LCD n` after a changed expression reaches the display. Repeated tags can share one refresh. IDs 0, 1, 9 and 14 mean neutral, happy, surprised and relaxed. An unknown tag produces `RX 21` and selects neutral.
- See the [tag table](../../firmware/xiaozhi_bk7258/emotion.h) for IDs 0–20 and [avatar.h](../../firmware/xiaozhi_bk7258/avatar.h) for the pixel art. Recreate the previews offline with the [host tests and preview script](../../firmware/xiaozhi_bk7258/README.md#windows-build).

## PC2.1 · F5 Bluetooth speaker

![TURN 20 pairing, connected and streaming](../../assets/xz-turn20-deck.png)

The previews use example counters. PC2.1 uses an [extended USB-only build](build.md). PC2 remains separately buildable.

1. Press **F1** when XiaoZhi is ready. Wait for 正在聆听 and say **“进入蓝牙音箱”**. Pause or press F1 to submit. The board switches on receipt of the speech recognition result, before the assistant speaks. **F5** also opens the speaker from standby or during a conversation.
2. Select **RoboMon Audio** on your phone within 120 seconds. Only open pairing when needed. Forget a stale phone pairing if necessary.
3. Start with the wheel and phone volume low. Select the device for media output. V/B changes digital volume. The deck shows the input rate. Press **F8** to see details and press it again to return. F5 or Esc disconnects and waits for the decoder to release PWM. If Wi-Fi was up it will attempt to reconnect. Wait for 小智就绪, then press F1 to start a new conversation.
4. [Classic Bluetooth A2DP](../../firmware/picocalc_bk7258/ap/speaker.c) accepts SBC. The [resampler](../../firmware/xiaozhi_bk7258/bt_pcm.h) handles 16, 32, 44.1 and 48 kHz, mixes stereo, filters higher rates and feeds both speakers the same 16 kHz signal. This mode has no headset microphone. The standalone diagnostics still route Bluetooth to J9.

The [command matcher](../../firmware/xiaozhi_bk7258/speaker_request.h) accepts complete Chinese requests such as “切换到蓝牙音箱模式” or “打开蓝牙音响”. It ignores assistant replies and questions such as “怎么进入蓝牙音箱”. Voice entry requires an online recognition result. Speaker mode pauses Wi-Fi. Both microphones stay off by default until you enroll a phrase.

The [BK7258](https://www.bekencorp.com/en/goods/detail/cid/60.html) supports 2.4 GHz single-band Wi-Fi 6 (802.11b/g/n/ax). The CP enables WIFI6 and WIFI6_CODE_STACK. A 5 GHz-only network will not appear. After receiving an IP the application queries SDK support mode. A value of 2 indicates HE support. It does not measure throughput or per-packet modulation.

The standalone serial command **ap_cmd xz bt** reports status. Replace bt with bton to enter or btoff to exit. MODE 0 is idle, 1 is waiting, 2 is connected, 3 has an active decoder and 4 indicates an initialization error. FRAMES counts decoded SBC frames accepted by the output. DROPS includes queue, parser and output failures. The sample played phone audio with a rising frame count. F2 replayed both channels clearly after exit. F5 reopened speaker mode.

### TURN 21 · Diagnosing long Bluetooth sessions

Small differences between the phone's SBC delivery clock and the PWM clock can build up over minutes. The [resampler](../../firmware/xiaozhi_bk7258/bt_pcm.h) follows average speaker queue depth and corrects its conversion ratio by at most ±0.2%. The hardware stays at 16 kHz. The [receiver](../../firmware/picocalc_bk7258/ap/speaker.c) copies each packet into a fixed buffer and queues a pointer. The communications core and watchdog configuration are unchanged.

Run `ap_cmd xz bt` during playback or after exit. If a boot screen appears, read the counters before cycling power. A new boot replaces the previous reset reasons.

| Serial message | Fields in order |
| --- | --- |
| `HEALTH` | Uptime in ms, AP reset code, CP reset code, current and minimum free heap, current and minimum free PSRAM, XiaoZhi reply packet count |
| `BTLINK PWM` | Pending output samples before the last conversion, correction relative to the nominal step of 16000. A negative correction drains a backlog |
| `BTLINK FLOW` | Occupied buffers, peak occupancy, full queue or pool events, invalid input or decode failures, output failures, A2DP disconnect reason plus one, ACL disconnect reason plus one |

Up to ten buffers can be queued and one held by the decoder. A zero disconnect field means the event has not occurred. A2DP values 1 and 2 indicate normal and abnormal disconnects respectively. The [pinned SDK](build.md) defines CP reset code 16 as `RESET_SOURCE_NMI_WDT` in `cp/include/components/system.h`. This identifies the reset class. Locating the stalled task requires additional evidence. Treat packet drops and device resets as separate observations.

### TURN 20 · Reading the turntable

The cyan label indicates pairing with a countdown. Purple means connected and waiting for playback. Once audio frames arrive, the tonearm drops and markers orbit the gold skull. The arm parks on the next refresh after decoding stops or 400 ms pass without new frames. Some phones keep sending silence when paused. In that case the markers can keep moving while the meters fade to zero.

The mirrored [meters](../../firmware/xiaozhi_bk7258/bt_bands.h) show the same 16 kHz mono PCM accepted by the speaker queue. From the disc outward the band centers are 94, 172, 312, 562, 1000, 1780, 3150 and 5500 Hz. These readings represent digital signal levels. The title is the device name. The receiver does not fetch track titles, cover art or playback position.

![Deck](../../assets/xz-pc21-playing.png) ![F8 details](../../assets/xz-pc21-detail.png)

**F8** toggles the display without interrupting audio. Details include the SBC input rate, speaker output rate, decoded frame count, drops and peak level. Both views retain local listening status and V/B volume control. Voice enrollment takes priority over both views.

### Offline voice return

1. Open the speaker page with **F5**. No phone is required for enrollment. If connected, pause playback first.
2. Press **F6** once. Wait for 请说 and say **“返回小智”**. Stop, wait for **2/2**, then repeat at a similar pace and distance. Start within 10 seconds of each prompt. Watch the level meter and pause for about half a second after the phrase. If prompted, wait for 现在请说 again and repeat just that example. Pressing F6 restarts both steps.
3. When 本地监听 appears, say the phrase on its own and pause. A match closes the microphones and exits Bluetooth. If Wi-Fi was active, wait for 小智就绪 and press F1 to begin a conversation. Returning does not send the next utterance automatically.
4. The templates survive reboot. Use **F6** to retrain, or press **F7**, wait for the prompt and press **F7** again within four seconds to delete them. F5 or Esc always exits, including during training.

**If enrollment stalls**  Say all four syllables together, at your normal pace and distance. If the examples differ in duration or pronunciation, speak once more on cue. Saving requires two matching examples. Ten seconds without speech or four failed attempts at one step end training. An unmatched pair never replaces the saved phrase.

The [local matcher](../../firmware/xiaozhi_bk7258/wake_match.h) compares pronunciation and rhythm with two examples. It cannot verify the words or the speaker's identity. Similar sounds and replayed speech may trigger it. If you miss a match, lower the volume or pause playback.

The display indicates microphone use during enrollment and on the speaker page after enrollment. No microphone audio goes to the phone or cloud in this mode. One 772-byte record holds features, durations, version and checksum. Keep full flash backups private. Remove the templates before transferring the board. Logical deletion does not guarantee physical erasure of old flash pages.

`ap_cmd xz bt` prints `WAKE STAT` with threshold, page, microphone state, frames in this speaker session and matches since boot. Zero threshold means there is no valid template. Match and miss logs show duration in frames, two distances and the threshold. Lower distances indicate a closer match. Serial commands cannot enroll or erase a phrase.

## Start offline

| Key | Action |
| --- | --- |
| F3 | Turn the wheel down, test left, right and both, then adjust the analog wheel |
| F2 | Wait for 本地录音, talk for three seconds, then listen to CH1 and CH2 in order on both speakers. F2 or Esc cancels. Local clips stay in RAM and are cleared after use |
| V / B | Digital volume 0–25, default 12. The physical wheel adds independent analog attenuation |
| Up / Down | Adjust display light on the home page |
| F4 | Up/down selects, left/right adjusts. Enter opens network or wake settings (PC2.1). F4 or Esc returns |
| F9 | Network options. Opening the menu preserves the current link |
| F1 | Start a conversation when ready. Press again while listening to finish input, or during playback to stop. Esc aborts |

F4 controls volume, local voice enhancement (default 2 of 3), interruption sensitivity (sensitive, normal, strict, off), continuous conversation, LCD light (16–240), keyboard light (0–240) and Wi-Fi. An existing interruption setting carries forward. Allow about 1.5 seconds of idle time for EasyFlash to save changes.

### Adjust playback level

TURN 18 keeps the **V / B** range of 0–25. Zero mutes playback. Steps 1–12 preserve the old curve. Steps 13–25 progressively lift quieter signals. Start with the analog wheel low, especially if the board already has 25 saved. Phone media volume also affects F5.

| Source | Processing at 25 |
| --- | --- |
| XiaoZhi replies | Level control per 20 ms frame, up to 8× after filtering with the same peak limit |
| F5 Bluetooth | Up to 3× after resampling, with its own gain state |
| F2 local replay | Up to 1.75× after the selected replay profile. Microphone input gain stays unchanged |
| F3 reference | Each sine peak rises from 24576 to 29696 with the original fades. The third burst drives both sides with the same signal |

[Playback gain and limiting](../../firmware/xiaozhi_bk7258/playback_gain.h) affect output only. These are digital gain limits. Loud sources gain less. Compare the third burst with the first two. If all three are quiet, unplug headphones, check that the wheel changes the level and inspect the carrier's audio path.

**Speech detail**  Steps 21–25 progressively mix in [speech enhancement](../../firmware/xiaozhi_bk7258/reply_lift.h). It reduces low-frequency excursions, emphasizes consonants and follows speech energy in 20 ms frames. The two paths are mixed in parallel. Their gains do not multiply. Step 20 and below retain TURN 12 processing. This stage does not affect Bluetooth, F2 or F3.

The [driver](../../firmware/picocalc_bk7258/ap/pc_speaker.c) eases to silent PWM duty over 4 ms on a cut. On buffer underflow it holds the last sample for 2 ms before easing to silence. The existing bias ramp still handles shutdown.

`OUT REPLY` logs queued samples, input RMS, processed RMS, processed peak and final volume setting. The levels precede the final volume multiplier. `OUT TONE` and `OUT CLIP` report channel, volume, peak handed to the driver, underruns and return code. Tone channels 1–3 mean left, right and both. Clip channels 1–2 identify the microphones. None of these values measure acoustic sound pressure.

### Interrupting playback with two microphones

Choose 标准 (normal) in **F4 → 语音打断**. Keep the wheel steady. First let a short answer finish without speaking. Then request a longer answer and interrupt it mid-sentence at a normal speaking level. Say one complete sentence and check the first few words in the on-screen transcript. F1 or Esc cancels manually.

- The [double-talk detector](../../firmware/xiaozhi_bk7258/double_talk.h) accounts for queued ADC samples, then searches 0–128 samples of delay between the actual PWM output and each microphone. It needs at least eight 20 ms frames with enough reference energy to learn the two echo paths at the start of a reply.
- Evidence accumulates when both microphones exceed expected leakage, agree with each other and differ from the playback reference. TURN 16 also compares the two mics with playback at 50 Hz intervals from 150 through 2600 Hz. A foreground source can be quieter overall while remaining stronger in a few bins with similar levels and phase at both mics. This adds ordinary votes only.
- Normal requires five positive frames out of seven. Strict requires seven strong frames out of nine. Sensitive uses three of four and retains the original fast trigger. Off disables spoken interruption. Pause detection remains available.
- With TURN 17 at steps 13–25 in normal or sensitive mode, two hints in three frames can temporarily reduce speaker amplitude. The driver ramps to 1/16 in 8 ms and holds for 200 ms. Continued agreement between the microphones while the playback reference drops adds ordinary votes. Without confirmation the volume recovers over 48 ms. Probes are at least one second apart. Try strict mode to compare if playback dips. The stored volume is unchanged.
- A confirmed interruption stops playback. A rolling PSRAM buffer holds processed mono samples. TURN 16 selects the last 600 ms and extends that window to at most 1.5 s if both mics picked up an earlier onset. When their levels agree, correlation with playback is low and the echo canceller has attenuated the sound, the firmware aligns the mics and subtracts the component correlated with playback. If only a few bands separate the sources, the firmware can reconstruct those bands. Other frames keep the SDK output.
- After listen-start, three silent packets over 180 ms precede the selected frames. The first 180 ms of buffered speech then runs at the normal 60 ms packet interval. Live capture continues throughout. TURN 18 drains the microphone DMA queue in order on interruption. During catch-up, it encodes at most one 60 ms packet for every two 20 ms input blocks. Normal cadence resumes once caught up. Automatic stop can discard only excess trailing silence. Strong overlap may still obscure words.
- This is acoustic detection, without speaker identification. Other people nearby may trigger it. Obstructions, movement and sudden wheel changes can alter the echo paths.
- `DT FRAME` logs frame index, reference level, two mic levels, two correlations to the reference, inter-mic correlation, two expected echo levels, post-AEC level, first-channel lag and evidence grade. Correlations use 256 for a perfect match. Grades 0, 1 and 2 denote none, probable and strong. `DT CUT` identifies a dual-mic trigger. `DT HEAD` reports selected and repaired 20 ms frames. `DT BAND` counts additional votes from the spectral test. `DT PROBE` counts temporary level reductions and matching foreground frames. `DT PCM` counts coherent frames, frames with mean absolute amplitude of at least 180, and frames at 32–179. The first count may overlap the other two. Levels alone cannot confirm an accurate transcript. `DT END` reports processed frames, learning count (saturates at 255), candidates and maximum correlation analysis time in microseconds. The three `ADC FIFO` fields give maximum pending stereo sample pairs (320 per block), 20 ms blocks explicitly skipped by software, and elapsed milliseconds from block 1 to 50 (normally about 980, or zero for a shorter turn). They cannot establish hardware overruns or network delivery. Online questions still go to the configured service.

## F4 custom wake phrase

PC2.1 (the `--bt` build, TURN 10 onwards) supports one standby wake phrase. It is off until you enroll. The standard PC2 layout supports manual conversation with **F1**.

1. From home press **F4 → ↑ → ↑** to select 学习唤醒词. Press **Enter** to open the page and **Enter** again to start. Enrollment works offline.
2. Choose a distinctive phrase of about four syllables. Wait for 现在请说 at **1/2**, say it once and pause. Repeat at the **2/2** prompt at a similar pace and distance. If asked, repeat just the current sample. **Esc** cancels. Wait for 已学会 to confirm that the device saved it.
3. Press **Esc → F4** to go home. Once connected and activated, look for 本地唤醒监听中 below 小智就绪. Say the phrase alone. Wait for **正在聆听** before asking a question. Speaking the phrase and question together may clip the question.
4. **Esc** ends the conversation. Local matching resumes on the ready home screen. On the learning page, select 待机唤醒 and press Enter to toggle it. Both the switch and the features survive reboot. Select 删除唤醒词 and confirm with Enter to delete the phrase. The F5 speaker return phrase is independent.

**Privacy**  Enrollment and matching run on the board. Only features and the switch state persist. Wake audio stays in RAM. Standby matching pauses in menus, offline and during other audio tasks. A match stops local capture and starts the same session as F1. Audio captured during online listening goes to the configured XiaoZhi service. Similar sounds and recordings can trigger a match. Keep this feature off and use F1 in shared spaces if needed.

[Standby logic](../../firmware/xiaozhi_bk7258/standby.h) and [storage](../../firmware/xiaozhi_bk7258/call_profile.h) use a separate `xz_call_v1` record. Send `ap_cmd xz call` to read `CALL STAT`. The fields are saved, enabled, monitoring, training (1 for yes, 0 for no) and the number of matches since boot. If monitoring is 0, check that the home screen says 小智就绪. Serial access cannot enroll, enable or erase a phrase.

## Provision Wi-Fi

![Network setup](../../assets/xz-pc2-wifi.png) ![Scan](../../assets/xz-pc2-list.png)

The initial upgrade waits for local confirmation before reusing legacy credentials. A successful selection enables reconnect on further boots. Select an option with the arrow keys and Enter.

1. **Scan** shows up to 24 nearby 2.4 GHz networks ordered by signal strength. F5 refreshes. Enter selects a name. Type the masked password, Backspace edits, Enter submits and Esc cancels. Inactive editing expires after 90 seconds.
2. **Hidden network** accepts a printable ASCII name and password. Leave the password blank for an open network. Select non-ASCII names from the scan or use a phone.
3. **Phone setup** starts an open hotspot for up to 180 seconds, for at most two devices. Use the name on screen. Open http://192.168.4.1 on the phone. Submission acknowledges receipt. The AP closes before the device attempts to join the target network. Check the PicoCalc for the IP result. Esc closes the AP.
4. **Reconnect** uses the last successful profile. A join waits up to 20 seconds. A dropped link gets up to three retries. The unit stays offline after failure.
5. **Forget** requires a second Enter. This clears the saved network and associated service URL while keeping the client identity and preferences.

Starting a scan, phone setup or network switch disconnects the prior session. A replacement profile is saved only after an IP is acquired. Treat flash dumps, credentials and activation codes as private. Keyboard entry keeps the saved service URL. The phone page accepts a trusted HTTPS OTA address. Leaving that field blank selects the default service.

## Online conversation

After obtaining an IP, press Enter to return. Follow any activation prompt on the device. Wait for 小智就绪 before F1. In MQTT mode the control connection stays open while idle. Press F1 to open the audio channel and wait for 聆听 before speaking. Esc closes the audio channel. In continuous mode the device submits the turn after about 1.2 seconds of quiet following sustained speech. Wait for 聆听 after each reply, then speak again. In single-turn mode the board ends the turn after about 700 ms of silence following speech. Press F1 while listening to submit early. Pressing F1 while waiting for a reply or during playback cancels the conversation. Esc ends the conversation. The offline return phrase only exits speaker mode. It cannot start a cloud conversation.

**Recognition and retries**  Incoming reply captions do not replace the recognized question for the first 2.3 seconds. When a continuous turn with voice activity and submitted packets gets neither recognition nor a reply for 10 seconds, the device asks you to repeat once. The microphone stays active. Previous audio is never resent. A second timeout returns to standby. After recognition, the reply deadline is 30 seconds. Cancellation, disconnection and single-turn mode disable the retry.

The default endpoint is https://api.tenclass.net/xiaozhi/ota/ . Registration submits device identifiers, application details, SSID, IP and radio status. Online sessions send encoded voice. The server supplies MQTT/UDP or WebSocket parameters. The application ignores remote firmware downloads.

- [Audio](../../firmware/xiaozhi_bk7258/capture.c) processes two 16 kHz ADC channels in 20 ms frames. During ordinary listening the board chooses one channel from the initial levels, removes DC and applies [gradual gain and limiting](../../firmware/xiaozhi_bk7258/near_input.h) before Opus encoding. For interruption and offline phrase matching during playback, dual-mic AEC v3 uses recent PWM compare history including digital volume and gaps. Analog wheel position is outside that reference. Tune delay with the actual assembly.
- [Voice](../../firmware/xiaozhi_bk7258/voice.c) sends 60 ms mono Opus packets. A 24 kHz reply is resampled to 16 kHz. GP26/27 use P22/23 and a 40 kHz carrier. At steps 0–12, normal interruption has 160 ms grace and four qualifying frames. Pre-roll extends to 1.5 s when needed.
- [Network policy](../../firmware/xiaozhi_bk7258/network.h) runs on the voice task. The LCD uses a status snapshot. The [phone page](../../firmware/xiaozhi_bk7258/portal.html) is embedded during staging.
- [Host tests](../../firmware/xiaozhi_bk7258/verify.py) exercise session events, settings, retries, error cases, 14 base screen states and nine additional frames. One PC2 sample passed AP readback, silent concurrent capture and streaming, left/right driver calls and a station scan. On the assembled carrier, F3 sounded on each side, both F2 recordings were intelligible and F4 controls worked. On a provisioned PC2.1 TURN 5 device, the user confirmed two spoken replies, display updates and exit via Esc. The same audio channel logged 12 consecutive pairs of recognition and response events. Transcript accuracy and false interruption rates were not measured.

On a standalone BK USB connection, use these commands individually. The offline pipe test discards captured frames and outputs digital zero. Scanning disconnects the current station.

~~~text
ap_cmd xz status
ap_cmd xz lcd
ap_cmd xz turn
ap_cmd xz speed
ap_cmd xz panel
ap_cmd xz linktest
ap_cmd xz pipe
ap_cmd xz tone
ap_cmd xz scan
ap_cmd xz leave
~~~

### Checking a follow-up turn

Start with F1, ask two short questions and wait for the listening screen between them. Note whether you pressed F1 to submit. End with Esc.

- `ap_cmd xz turn` reports counters for the most recent turn. KEY starts with a button, AUTO follows playback, BARGE interrupts playback, and FINISH indicates manual submission.
- INPUT reports the frame count, selected channel, both initial level sums, input peak, limited samples, estimated floor and longest polling interval in milliseconds.
- HEALTH reports uptime in ms, AP and CP reset codes, current and minimum free heap bytes, current and minimum free PSRAM bytes and decoded reply packets. Check the startup banner and uptime for a reboot. Zero codes alone cannot identify a power fault.
- ADC counts processed 20 ms microphone blocks and VAD counts blocks above the speech gate. TX counts locally accepted audio packets including trailing silence. DROP counts local send failures. Look for STT recognition and TTS reply events to confirm a server response.
- COST reports elapsed time, capture processing (CAP), total encoding (ENC), slowest encode (MAX) and send time (SEND) in milliseconds. While idle, `ap_cmd xz speed` measures encoding of six 60 ms blocks of digital zeros. It exercises only the local encoder and never opens the microphone, plays audio or transmits the blocks.
- While idle, `ap_cmd xz panel` forces full-screen redraws at the voice CPU frequency for four seconds. Check for zero errors. `ap_cmd xz lcd` reports display task age in milliseconds, SPI timeout counters FIFO and END, and consecutive display failures BAD.
- `ap_cmd xz linktest` opens an audio channel on the configured service via MQTT and closes it as soon as the server replies. This sends no microphone data. Check for OPENING, PROBE OK and CLOSED. Use a real conversation to check recognition and the response.
