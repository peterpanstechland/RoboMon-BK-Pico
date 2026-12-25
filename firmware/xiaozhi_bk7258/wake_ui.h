#pragma once
#include <stdatomic.h>

/* Single writer on the application task. The LCD only reads the state. */
enum WakePage {
    WK_OFF, WK_PREP1, WK_SAY1, WK_PREP2, WK_SAY2, WK_SAVED, WK_LISTEN,
    WK_RETRY, WK_PAUSE, WK_CONFIRM, WK_ERASED, WK_FAULT, WK_STORE_ERROR,
    WK_START
};
static _Atomic unsigned wake_page;
enum WakeHint { WH_NONE, WH_SHORT, WH_LONG, WH_WEAK, WH_SPEED, WH_DIFFERENT, WH_TIMEOUT };
static _Atomic unsigned wake_note, wake_meter;
