/* PicoCalc speaker and local dual microphone example. */
#include "board.h"
#include "pc_mic.h"
#include "pc_speaker.h"
#include "pc_voice_gain.h"
#include <common/bk_include.h>
#include <driver/gpio.h>
#include "bk_private/bk_cli.h"
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include "pc_font.h"

static unsigned level = 2, profile = 2, out_rms[2];
static Meter m[2];
static _Atomic int job;
static _Atomic bool cancel;
static bool lcd;
static char buf[160];
#define LOG(...)                                                                                   \
    do {                                                                                           \
        snprintf(buf, sizeof buf, "SPK " __VA_ARGS__);                                             \
        pc_log(buf);                                                                               \
    } while (0)
static void label(unsigned y, unsigned scale, uint16_t color, const char *s)
{
    static uint16_t line[288];
    size_t n = strlen(s);
    if (!lcd || n * 6 * scale > 288)
        return;
    unsigned off = (288 - n * 6 * scale + scale) / 2;
    for (unsigned j = 0; j < 7; j++) {
        for (unsigned x = 0; x < 288; x++)
            line[x] = 0x0863;
        for (unsigned i = 0; i < n; i++)
            for (unsigned k = 0; k < 5; k++)
                if (glyph(s[i])[k] & (1u << j))
                    for (unsigned t = 0; t < scale; t++)
                        line[off + (i * 6 + k) * scale + t] = color;
        for (unsigned t = 0; t < scale; t++)
            if (pc_lcd_blit(16, y + j * scale + t, 288, 1, line, 288)) {
                lcd = false;
                return;
            }
    }
}
static void panel(const char *status)
{
    label(65, 3, 0x57f6, status);
}
static void levels(unsigned a, unsigned b)
{
    char line[24];
    snprintf(line, sizeof line, "%u / %u", a, b);
    label(145, 3, 0xffff, line);
}
static int play(const int16_t *clip, unsigned n, unsigned route)
{
    pc_spk_stats st;
    int rc = pc_spk_play(clip, n, route, level, &cancel, &st);
    LOG("OUT %u N %u US %u EMPTY %u CHANGES %u RC %d", route, st.samples, st.us, st.underrun,
        st.shadow_changes, rc);
    LOG("PINS L %u R %u SAME %u J9 %u", st.left_edges, st.right_edges, st.same,
        !!bk_gpio_get_output((gpio_id_t)RM_AMP));
    return rc;
}
/* Use the existing, tapered test buffer from the BK audio meter. */
static int probe(unsigned route, bool long_test)
{
    unsigned n = long_test ? SAMPLES : 3840;
    int16_t *clip = pc_frame_alloc(n * sizeof *clip);
    if (!clip)
        return 2;
    for (unsigned i = 0; i < n; i++)
        clip[i] = (int16_t)(burst_pcm(i) * 3);
    /* The stored probe already tapers over 10 ms. Extend its last
     * 30 ms with a second smooth gain taper without changing the peak. */
    if (!long_test)
        for (unsigned j = 0; j < 480; j++) {
            int q = (int)(j * j * (3 * 480 - 2 * j) / (480 * 480));
            clip[n - 1 - j] = (int16_t)(clip[n - 1 - j] * q / 480);
        }
    panel(route == PC_LEFT ? "LEFT" : route == PC_RIGHT ? "RIGHT" : "BOTH");
    pc_ms(220);
    int rc = play(clip, n, route);
    pc_frame_free(clip);
    return rc;
}
static int replay(unsigned c, int16_t *clip)
{
    out_rms[c] = speech_shape(clip, m + c, profile);
    char line[26];
    snprintf(line, sizeof line, "OUT %u / %u", out_rms[0], out_rms[1]);
    label(171, 2, 0x57f6, line);
    panel(c ? "PLAY 2 / BOTH" : "PLAY 1 / BOTH");
    LOG("PLAY %u PROFILE %u", c + 1, profile);
    pc_ms(250);
    return play(clip, SAMPLES, PC_BOTH);
}
static void recording_started(void)
{
    panel("TALK / 3 S");
    pc_out(RM_LED, true);
}

static int capture(void)
{
    int16_t *clips = pc_frame_alloc(2 * SAMPLES * sizeof *clips);
    if (!clips)
        return 2;
    out_rms[0] = out_rms[1] = 0;
    label(171, 2, 0x57f6, "");
    levels(0, 0);
    memset(m, 0, sizeof m);
    for (int i = 3; i > 0 && !cancel; i--) {
        char msg[] = "READY 3";
        msg[6] = '0' + i;
        panel(msg);
        pc_out(RM_LED, true);
        pc_ms(140);
        pc_out(RM_LED, false);
        pc_ms(860);
    }
    int rc = pc_mic_record(clips, 2 * SAMPLES, m, &cancel, recording_started);
    pc_out(RM_LED, false);
    if (!rc && !cancel) {
        levels(overall(m), overall(m + 1));
        rc = replay(0, clips);
        if (!rc && !cancel) {
            pc_ms(850);
            rc = replay(1, clips + SAMPLES);
        }
    }
    pc_mic_clear(clips, 2 * SAMPLES * sizeof *clips);
    pc_frame_free(clips);
    pc_mic_clear(m, sizeof m);
    return rc;
}
#define VERSION "PC SPK 1.3 / EVT R1"
static void queue(char op)
{
    int ready = 0;
    if (!atomic_compare_exchange_strong(&job, &ready, op))
        pc_log("SPK BUSY");
}
static void cli(char *out, int size, int argc, char **argv)
{
    (void)out;
    (void)size;
    if (argc != 2 || strlen(argv[1]) != 1)
        return;
    char op = argv[1][0];
    if (op == '?') {
        pc_log(VERSION);
        return;
    }
    if (op == 'x') {
        cancel = true;
        return;
    }
    /* Record is local-key only. */
    if (op && strchr("plrtbns", op))
        queue(op);
}
static void volume_label(void)
{
    char line[24];
    snprintf(line, sizeof line, "N -   LEVEL %u/4   + B", level);
    label(263, 2, 0xc63a, line);
}
static void profile_label(void)
{
    char line[25];
    snprintf(line, sizeof line, "SPK 1.3   G VOICE %u/3", profile);
    label(294, 2, 0x57f6, line);
}
static void run_job(int op)
{
    int rc = 0;
    cancel = false;
    LOG("START %c LV %u", op, level);
    switch (op) {
    case 'g':
        profile = profile % 3 + 1;
        profile_label();
        break;
    case 'n':
        if (level > 1)
            level--;
        volume_label();
        break;
    case 'b':
        if (level < 4)
            level++;
        volume_label();
        break;
    case 'l':
        rc = probe(PC_LEFT, false);
        break;
    case 'r':
        rc = probe(PC_RIGHT, false);
        break;
    case 's': {
        static const int16_t silence[BLOCK] = {0};
        panel("SILENT TEST");
        rc = play(silence, BLOCK, PC_BOTH);
        break;
    }
    case 't':
        rc = probe(PC_BOTH, true);
        break;
    case 'p':
        rc = probe(PC_LEFT, false);
        if (!rc && !cancel) {
            pc_ms(480);
            rc = probe(PC_RIGHT, false);
        }
        break;
    case 'v':
        rc = capture();
        break;
    }
    if (cancel)
        rc = 14;
    if (rc) {
        char txt[16];
        snprintf(txt, sizeof txt, "CHECK %d", rc);
        panel(txt);
    } else
        panel("READY");
    LOG("END %c RC %d", op, rc);
}
void pc_run(void)
{
    static const struct cli_command cmd = {"spk", "PicoCalc onboard speaker", cli};
    if (rm_pin_setup() != PC_OK || pc_hw_setup() != PC_OK) {
        pc_log("SPK GPIO ERROR");
        return;
    }
    pc_out(RM_AMP, false);
    lcd = pc_lcd_init() == PC_OK;
    uint8_t light;
    if (lcd) {
        (void)pc_light(false, 160, &light);
        lcd = pc_lcd_fill(0, 0, 320, 320, 0x0863) == PC_OK;
        label(18, 2, 0x57f6, "PICOCALC / SPEAKERS");
        panel("READY");
        label(114, 2, 0xc63a, "CH1 RMS / CH2 RMS");
        levels(0, 0);
        label(193, 2, 0xffff, "P TEST  L/R   S SILENT");
        label(227, 2, 0xffcb, "V RECORD + PLAY 1 2");
        volume_label();
    }
    if (cli_register_command(&cmd) != BK_OK) {
        pc_log("SPK CLI ERROR");
        return;
    }
    pc_log(VERSION);
    uint8_t bios = 0;
    bool keys = false;
    unsigned retry = 0, errors = 0;
    for (;;) {
        if (!keys && !retry) {
            keys = pc_keyboard_version(&bios) == PC_OK;
            if (keys)
                profile_label();
            else
                label(294, 2, 0xffcb, "WAIT FOR KEYBOARD");
            retry = 60;
            if (keys)
                LOG("KEYS %u", bios);
        }
        if (retry)
            --retry;
        if (keys && !job) {
            pc_key k = {0};
            if (pc_keyboard_read(&k)) {
                if (++errors >= 5) {
                    keys = false;
                    retry = 0;
                    errors = 0;
                }
            } else {
                errors = 0;
                if (k.state == PC_DOWN && k.code && strchr("pPlLrRvVbBnNgGsS", k.code))
                    queue(k.code | 32);
            }
        }
        if (job) {
            run_job(job);
            job = 0;
        }
        pc_ms(15);
    }
}
