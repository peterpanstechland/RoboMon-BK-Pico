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

/* Standby phrase status is independent of the F6 Bluetooth command. */
enum CallNotice { CN_NONE, CN_SAVED, CN_ON, CN_OFF, CN_ERASED, CN_EMPTY,
                  CN_STORAGE, CN_CAPTURE, CN_RETRY, CN_CANCEL, CN_BUSY };
static struct {
    _Atomic unsigned saved, enabled, monitor, training, notice, reason, request, paused;
} call_ui;
