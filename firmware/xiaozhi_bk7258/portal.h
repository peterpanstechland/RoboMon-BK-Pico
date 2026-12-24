#pragma once
#include <stddef.h>
#include <stdint.h>
/* Official hotspot provisioning: open AP Xiaozhi-XXXX at 192.168.4.1. */
int xz_portal_start(char *name, unsigned cap);
void xz_portal_stop(void);
int xz_portal_running(void);
/* Worker loop. link is RM_WIFI_*. Returns 1 once when the phone's network is up. */
int xz_portal_drive(unsigned link, uint32_t now);
/* Valid only in the same turn xz_portal_drive returns 1. Wipe key afterwards. */
void xz_portal_creds(char *ssid, unsigned ssid_n, char *key, unsigned key_n,
                     char *ota, unsigned ota_n);
/* 1 after the phone has received the success response. */
int xz_portal_release(void);
