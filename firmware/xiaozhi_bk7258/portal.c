#include "portal.h"
#include "board.h"
#include <common/bk_include.h>
#include <components/netif.h>
#include <modules/wifi.h>
#include <cJSON.h>
#include <lwip/sockets.h>
#include <os/os.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>



#include <strings.h>
#include <stdlib.h>

static const char page[] =
#include "portal_page.inc"
;
static _Atomic int running, alive, pending;
static char http_buf[2304];
static unsigned ap_ch;
static char ap_name[20];
static WifiProfile request;
static uint32_t submitted;
static int send_all(int fd, const char *p, unsigned n)
{
    while (n) {
        int w = send(fd, p, n, 0);
        if (w <= 0) return -1;
        p += w;
        n -= w;
    }
    return 0;
}
static int reply(int fd, const char *status, const char *type, const char *body)
{
    char head[160];
    unsigned n = body ? strlen(body) : 0;
    int h = snprintf(head, sizeof head,
        "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %u\r\n"
        "Connection: close\r\nCache-Control: no-store\r\n\r\n",
        status, type, n);
    if (h <= 0 || h >= (int)sizeof head || send_all(fd, head, h)) return -1;
    return n ? send_all(fd, body, n) : 0;
}
static int redirect(int fd)
{
    const char *r =
        "HTTP/1.1 302 Found\r\nLocation: http://192.168.4.1/\r\n"
        "Content-Length: 0\r\nConnection: close\r\n\r\n";
    return send_all(fd, r, strlen(r));
}
static void scan_json(int fd)
{
    cJSON *root = cJSON_CreateObject();
    cJSON *list = cJSON_AddArrayToObject(root, "ap_list");
    int n = rm_ap_count();
    if (n < 0) n = 0;
    for (int i = 0; i < n; i++) {
        cJSON *ap = cJSON_CreateObject();
        cJSON_AddStringToObject(ap, "ssid", rm_ap_name(i));
        cJSON_AddNumberToObject(ap, "rssi", rm_ap_rssi(i));
        cJSON_AddNumberToObject(ap, "authmode", rm_ap_auth(i));
        cJSON_AddItemToArray(list, ap);
    }
    char *text = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    reply(fd, "200 OK", "application/json", text ? text : "{\"ap_list\":[]}");
    cJSON_free(text);
}
static void submit(int fd, const char *body)
{
    cJSON *j = cJSON_Parse(body);
    const cJSON *s = cJSON_GetObjectItemCaseSensitive(j, "ssid");
    cJSON *k = cJSON_GetObjectItemCaseSensitive(j, "password");
    const cJSON *u = cJSON_GetObjectItemCaseSensitive(j, "ota_url");
    bool ok = !pending && !strstr(body, "\\u0000") && cJSON_IsString(s) &&
              cJSON_IsString(k) && cJSON_IsString(u) &&
              valid_wifi(s->valuestring, k->valuestring, u->valuestring);
    if (ok) {
        strcpy(request.ssid, s->valuestring);
        strcpy(request.key, k->valuestring);
        strcpy(request.url, u->valuestring);
    }
    if (cJSON_IsString(k)) scrub(k->valuestring, strlen(k->valuestring));
    cJSON_Delete(j);
    if (!ok) {
        reply(fd, "400 Bad Request", "application/json", "{\"accepted\":false}");
        return;
    }
    /* Send the acknowledgement before switching radios. A phone cannot
     * receive the DHCP result after its AP has gone away. */
    if (!reply(fd, "202 Accepted", "application/json", "{\"accepted\":true}")) {
        submitted = pc_now();
        pending = 1;
    } else scrub(&request, sizeof request);
}

static int captive(const char *path)
{
    static const char *const hit[] = {
        "/generate_204", "/gen_204", "/hotspot-detect.html",
        "/library/test/success.html", "/connecttest.txt", "/ncsi.txt",
        "/success.txt", "/canonical.html", "/fwlink", NULL
    };
    for (int i = 0; hit[i]; i++) if (!strcmp(path, hit[i])) return 1;
    return 0;
}
static void client_io(int fd)
{
    char *buf = http_buf;
    int n = 0;
    while (n < (int)sizeof http_buf - 1) {
        int r = recv(fd, buf + n, sizeof http_buf - 1 - n, 0);
        if (r <= 0) break;
        n += r;
        buf[n] = 0;
        if (strstr(buf, "\r\n\r\n")) break;
    }
    if (n <= 0) return;
    char method[8] = {0}, path[80] = {0};
    sscanf(buf, "%7s %79s", method, path);
    char *body = strstr(buf, "\r\n\r\n");
    if (body) body += 4;
    if (!strcmp(method, "GET") && !strcmp(path, "/scan")) scan_json(fd);
    else if (!strcmp(method, "POST") && !strcmp(path, "/submit")) {
        int len = -1, json = 0;
        for (char *p = buf; body && p < body - 2; ) {
            char *end = strstr(p, "\r\n");
            if (!end) break;
            if (!strncasecmp(p, "Content-Length:", 15)) {
                char *tail;
                long size = strtol(p+15, &tail, 10);
                if (tail != end || len != -1 || size < 1 || size > 1100) {
                    len = -1;
                    break;
                }
                len = (int)size;
            }
            if (!strncasecmp(p, "Content-Type: application/json", 30)) json = 1;
            p = end+2;
        }
        if (body && json && len > 0 && len < (int)sizeof http_buf - (body-buf)) {
            int need = (int)(body-buf) + len;
            while (n < need) {
                int got = recv(fd, buf+n, need-n, 0);
                if (got <= 0) break;
                n += got;
            }
            if (n == need && !memchr(body,0,len)) {
                buf[n] = 0;
                submit(fd, body);
            } else reply(fd, "400 Bad Request", "application/json", "{}");
        } else reply(fd, "400 Bad Request", "application/json", "{}");
    }
    else if (!strcmp(method, "GET") && captive(path)) redirect(fd);
    else if (!strcmp(method, "GET")) reply(fd, "200 OK", "text/html; charset=utf-8", page);
    else reply(fd, "404 Not Found", "text/plain", "not found");
    scrub(buf, sizeof http_buf);
}
static void portal_task(void *arg)
{
    (void)arg;
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    int on = 1;
    struct sockaddr_in a = {0};
    a.sin_family = AF_INET;
    a.sin_port = htons(80);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (fd < 0 || setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on) ||
        bind(fd, (struct sockaddr *)&a, sizeof a) || listen(fd, 2)) {
        if (fd >= 0) closesocket(fd);
        pc_log("PORTAL / HTTP FAILED");
        running = 0;
        alive = 0;
        rtos_delete_thread(NULL);
        return;
    }
    struct timeval tv = {3, 0};
    pc_log("PORTAL / HTTP 192.168.4.1");
    while (running) {
        fd_set r;
        FD_ZERO(&r);
        FD_SET(fd, &r);
        struct timeval wait = {0, 200000};
        if (select(fd + 1, &r, NULL, NULL, &wait) <= 0) continue;
        int c = accept(fd, NULL, NULL);
        if (c < 0) continue;
        setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
        client_io(c);
        closesocket(c);
    }
    closesocket(fd);
    alive = 0;
    rtos_delete_thread(NULL);
}
int xz_portal_running(void) { return running || alive; }
/* Least occupied of 1/6/11. Equal loads stay on 6, not the crowded default of 1. */
static int quiet_channel(void)
{
    static const int choice[] = {1, 6, 11};
    int load[3] = {0, 0, 0};
    int n = rm_ap_count();
    if (n < 0) n = 0;
    for (int i = 0; i < n; i++) {
        int ch = rm_ap_channel(i);
        int rssi = rm_ap_rssi(i);
        int weight = rssi > -50 ? 4 : rssi > -70 ? 2 : 1;
        for (int k = 0; k < 3; k++) if (ch == choice[k]) load[k] += weight;
    }
    int best = 1;
    for (int k = 0; k < 3; k++) if (load[k] < load[best]) best = k;
    return choice[best];
}
static int start_ap(const char *password)
{
    (void)password;
    netif_ip4_config_t ip = {0};
    strcpy(ip.ip, "192.168.4.1");
    strcpy(ip.mask, "255.255.255.0");
    strcpy(ip.gateway, "192.168.4.1");
    strcpy(ip.dns, "192.168.4.1");
    if (bk_netif_set_ip4_config(NETIF_IF_AP, &ip)) return -1;
    wifi_ap_config_t ap = WIFI_DEFAULT_AP_CONFIG();
    memset(ap.ssid, 0, sizeof ap.ssid);
    memset(ap.password, 0, sizeof ap.password);
    memcpy(ap.ssid, ap_name, strlen(ap_name));
    ap.channel = ap_ch ? ap_ch : quiet_channel();
    /* WPA2 on this softAP drops the phone and closes its login page.
     * The hotspot is open, one name, and gone after the handoff. */
    ap.security = WIFI_SECURITY_NONE;
    ap.max_con = 2;
    ap.disable_dns_server = 0;
    int result = bk_wifi_ap_set_config(&ap);
    scrub(ap.password, sizeof ap.password);
    if (result || bk_wifi_ap_start()) return -1;
    if (bk_netif_set_ip4_config(NETIF_IF_AP, &ip)) {
        bk_wifi_ap_stop();
        return -1;
    }
    ap_ch = ap.channel;
    return 0;
}
int xz_portal_start(char *name, unsigned cap, const char *password)
{
    (void)password;
    if (alive || running) return -1;
    uint8_t m[6] = {0};
    if (bk_wifi_sta_get_mac(m) && bk_wifi_ap_get_mac(m)) return -1;
    snprintf(ap_name, sizeof ap_name, "Xiaozhi-%02X%02X", m[4], m[5]);
    snprintf(name, cap, "%s", ap_name);
    ap_ch = 0;
    if (start_ap(password)) return -1;
    pending = 0;
    running = alive = 1;
    if (rtos_create_thread(NULL, BEKEN_DEFAULT_WORKER_PRIORITY, "portal",
                           portal_task, 12288, NULL)) {
        running = alive = 0;
        bk_wifi_ap_stop();
        return -1;
    }
    {
        char line[48];
        snprintf(line, sizeof line, "PORTAL / %s / CH %u / OPEN", ap_name, ap_ch);
        pc_log(line);
    }
    pc_log("PORTAL / WAIT 192.168.4.1");
    return 0;
}

void xz_portal_stop(void)
{
    running = 0;
    bk_wifi_ap_stop();
    uint32_t t = pc_now();
    while (alive && pc_now() - t < 3600) pc_ms(10);
    if (!alive) {
        scrub(&request, sizeof request);
        pending = 0;
    }
}

int xz_portal_take(WifiProfile *candidate)
{
    if (!pending || pc_now() - submitted < 800) return 0;
    *candidate = request;
    return 1;
}
