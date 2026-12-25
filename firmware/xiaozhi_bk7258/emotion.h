/* Only names or explicit emoji sent by the service are interpreted.
 * Never infer a mood by searching the user's transcript or spoken text. */
#pragma once
#include <string.h>
typedef enum {
    FACE_NEUTRAL,
    FACE_HAPPY,
    FACE_LAUGHING,
    FACE_FUNNY,
    FACE_SAD,
    FACE_ANGRY,
    FACE_CRYING,
    FACE_LOVING,
    FACE_EMBARRASSED,
    FACE_SURPRISED,
    FACE_SHOCKED,
    FACE_THINKING,
    FACE_WINKING,
    FACE_COOL,
    FACE_RELAXED,
    FACE_DELICIOUS,
    FACE_KISSY,
    FACE_CONFIDENT,
    FACE_SLEEPY,
    FACE_SILLY,
    FACE_CONFUSED,
    FACE_COUNT
} XzFace;
static const char *const face_names[FACE_COUNT]={
    "neutral",
    "happy",
    "laughing",
    "funny",
    "sad",
    "angry",
    "crying",
    "loving",
    "embarrassed",
    "surprised",
    "shocked",
    "thinking",
    "winking",
    "cool",
    "relaxed",
    "delicious",
    "kissy",
    "confident",
    "sleepy",
    "silly",
    "confused",
};

static inline int face_lookup(const char *value)
{
    if (!value || !*value) return -1;
    char s[32];
    unsigned n=0;
    while (*value==' ' || *value=='\t') value++;
    while (*value && n+1<sizeof s) {
        char c=*value++;
        s[n++]=c>='A' && c<='Z'?c+('a'-'A'):c;
    }
    if (*value) return -1;
    while (n && (s[n-1]==' ' || s[n-1]=='\t')) --n;
    s[n]=0;
    for (int k=0;k<FACE_COUNT;k++)
        if (!strcmp(s,face_names[k])) return k;
    static const struct { const char *tag; XzFace face; } other[]={
        {"smile", FACE_HAPPY},
        {"joy", FACE_HAPPY},
        {"smiling", FACE_HAPPY},
        {"开心", FACE_HAPPY},
        {"高兴", FACE_HAPPY},
        {"😊", FACE_HAPPY},
        {"😀", FACE_HAPPY},
        {"😄", FACE_HAPPY},
        {"laugh", FACE_LAUGHING},
        {"haha", FACE_LAUGHING},
        {"😂", FACE_LAUGHING},
        {"😆", FACE_LAUGHING},
        {"joking", FACE_FUNNY},
        {"🤣", FACE_FUNNY},
        {"unhappy", FACE_SAD},
        {"难过", FACE_SAD},
        {"😔", FACE_SAD},
        {"🙁", FACE_SAD},
        {"😢", FACE_SAD},
        {"mad", FACE_ANGRY},
        {"生气", FACE_ANGRY},
        {"😠", FACE_ANGRY},
        {"😡", FACE_ANGRY},
        {"cry", FACE_CRYING},
        {"😭", FACE_CRYING},
        {"love", FACE_LOVING},
        {"heart", FACE_LOVING},
        {"😍", FACE_LOVING},
        {"🥰", FACE_LOVING},
        {"❤️", FACE_LOVING},
        {"shy", FACE_EMBARRASSED},
        {"blush", FACE_EMBARRASSED},
        {"😳", FACE_EMBARRASSED},
        {"surprise", FACE_SURPRISED},
        {"amazed", FACE_SURPRISED},
        {"😮", FACE_SURPRISED},
        {"😯", FACE_SURPRISED},
        {"shock", FACE_SHOCKED},
        {"scared", FACE_SHOCKED},
        {"😱", FACE_SHOCKED},
        {"😲", FACE_SHOCKED},
        {"think", FACE_THINKING},
        {"思考", FACE_THINKING},
        {"🤔", FACE_THINKING},
        {"wink", FACE_WINKING},
        {"😉", FACE_WINKING},
        {"sunglasses", FACE_COOL},
        {"😎", FACE_COOL},
        {"relax", FACE_RELAXED},
        {"calm", FACE_RELAXED},
        {"😌", FACE_RELAXED},
        {"yummy", FACE_DELICIOUS},
        {"😋", FACE_DELICIOUS},
        {"kiss", FACE_KISSY},
        {"😘", FACE_KISSY},
        {"smug", FACE_CONFIDENT},
        {"proud", FACE_CONFIDENT},
        {"😏", FACE_CONFIDENT},
        {"sleep", FACE_SLEEPY},
        {"tired", FACE_SLEEPY},
        {"😴", FACE_SLEEPY},
        {"playful", FACE_SILLY},
        {"😜", FACE_SILLY},
        {"🤪", FACE_SILLY},
        {"confuse", FACE_CONFUSED},
        {"puzzled", FACE_CONFUSED},
        {"😕", FACE_CONFUSED},
        {"😵", FACE_CONFUSED},
        {"normal", FACE_NEUTRAL},
        {"idle", FACE_NEUTRAL},
        {"🙂", FACE_NEUTRAL},
        {"😐", FACE_NEUTRAL},
    };
    for (unsigned k=0;k<sizeof other/sizeof *other;k++)
        if (!strcmp(s,other[k].tag)) return other[k].face;
    return -1;
}
