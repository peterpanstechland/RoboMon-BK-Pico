/* Only the user's complete STT utterance may request the speaker. Match
 * a short allowlist, never a substring in a question, denial or TTS text. */
#pragma once
#include <string.h>

static int speaker_prefix(const char **p, const char *prefix)
{
    size_t len = strlen(prefix);
    if (strncmp(*p, prefix, len)) return 0;
    *p += len;
    return 1;
}

static int speaker_request(const char *text)
{
    char words[96];
    size_t n = 0;
    while (*text) {
        if (*text == ' ' || *text == '\t' || *text == '\n' || *text == '\r') {
            ++text;
            continue;
        }
        if (speaker_prefix(&text, "　")) continue;
        if (n + 1 >= sizeof words) return 0;
        words[n++] = *text++;
    }
    words[n] = 0;
    const char *p = words;
    if (speaker_prefix(&p, "小智") && !speaker_prefix(&p, "，"))
        speaker_prefix(&p, ",");
    speaker_prefix(&p, "请");
    speaker_prefix(&p, "帮我");

    if (!speaker_prefix(&p, "进入") && !speaker_prefix(&p, "打开") &&
        !speaker_prefix(&p, "切到") && !speaker_prefix(&p, "切换到") &&
        !speaker_prefix(&p, "开启") && !speaker_prefix(&p, "切换至"))
        return 0;
    if (!speaker_prefix(&p, "蓝牙音箱") && !speaker_prefix(&p, "蓝牙音响"))
        return 0;
    speaker_prefix(&p, "模式");
    return !*p || !strcmp(p, "。") || !strcmp(p, "！") ||
           !strcmp(p, ".") || !strcmp(p, "!");
}
