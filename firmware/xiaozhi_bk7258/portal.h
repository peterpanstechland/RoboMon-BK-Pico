#pragma once
#include "prefs.h"

/* One short-lived, password-protected AP. STA is stopped while this runs. */
int xz_portal_start(char *name, unsigned cap, const char *password);
void xz_portal_stop(void);
int xz_portal_running(void);
int xz_portal_take(WifiProfile *candidate);
