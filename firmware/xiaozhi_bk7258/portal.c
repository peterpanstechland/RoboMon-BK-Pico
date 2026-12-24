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



static const char page[] =
"<!DOCTYPE html><html lang=\"zh-CN\"><head><meta charset=\"utf-8\">"
"<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
"<title>小智配网</title><style>"
"body{font-family:sans-serif;margin:16px;background:#111;color:#eee}"
"button,input{font-size:16px;padding:10px;width:100%;margin:6px 0;box-sizing:border-box}"
".ap{background:#243;border:0;color:#eee;text-align:left}"
"</style></head><body><h2>小智配网</h2>"
"<p>选择网络并填写密码。高级选项可改 OTA 地址，留空则使用固件默认 "
"https://api.tenclass.net/xiaozhi/ota/ 。</p>"
"<div id=\"list\">正在扫描…</div>"
"<label>网络名<input id=\"ssid\"></label>"
"<label>密码<input id=\"pw\" type=\"password\"></label>"
"<details><summary>高级</summary>"
"<label>OTA 地址<input id=\"ota\" placeholder=\"https://api.tenclass.net/xiaozhi/ota/\"></label>"
"</details><button id=\"go\">连接</button><p id=\"msg\"></p><script>"
"async function scan(){let j={};try{j=await(await fetch('/scan')).json()}catch(e){}"
"const d=document.getElementById('list');d.innerHTML='';"
"(j.ap_list||[]).forEach(a=>{const b=document.createElement('button');b.className='ap';"
"b.textContent=a.ssid+'  '+a.rssi+' dBm';b.onclick=()=>document.getElementById('ssid').value=a.ssid;"
"d.appendChild(b)});if(!(j.ap_list||[]).length)d.textContent='没有扫到网络，稍后自动刷新'}"
"document.getElementById('go').onclick=async()=>{const msg=document.getElementById('msg');"
"msg.textContent='正在连接…';"
"const body=JSON.stringify({ssid:document.getElementById('ssid').value,"
"password:document.getElementById('pw').value,ota_url:document.getElementById('ota').value});"
"try{const j=await(await fetch('/submit',{method:'POST',headers:{'Content-Type':'application/json'},body})).json();"
"msg.textContent=j.success?'已连接，可以关闭此页':(j.error||'连接失败')}"
"catch(e){msg.textContent='请求失败'}};"
"scan();setInterval(scan,8000);</script></body></html>";

static _Atomic int running, alive, phase, cancel, release_ap;
static int listen_fd = -1;
static char ap_name[20];
static unsigned ap_ch;
static char req_ssid[33], req_key[64], req_ota[180], fail_reason[48];
static char got_ssid[33], got_key[64], got_ota[180];
static uint32_t join_at;

static void wipe(char *p, unsigned n)
{
    volatile char *q = p;
    while (n--) *q++ = 0;
}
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
static void json_copy(cJSON *o, const char *name, char *dst, unsigned cap)
{
    cJSON *v = cJSON_GetObjectItemCaseSensitive(o, name);
    dst[0] = 0;
    if (!cJSON_IsString(v) || !v->valuestring) return;
    snprintf(dst, cap, "%s", v->valuestring);
}
static int bad_key(const char *key)
{
    unsigned n = strlen(key);
    return n && (n < 8 || n > 63);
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
    if (phase) {
        reply(fd, "200 OK", "application/json",
              "{\"success\":false,\"error\":\"正在连接上一台网络\"}");
        return;
    }
    cJSON *j = cJSON_Parse(body);
    char ssid[33], key[64], ota[180];
    ssid[0] = key[0] = ota[0] = 0;
    if (j) {
        json_copy(j, "ssid", ssid, sizeof ssid);
        json_copy(j, "password", key, sizeof key);
        json_copy(j, "ota_url", ota, sizeof ota);
        cJSON_Delete(j);
    }
    if (!ssid[0] || strlen(ssid) > 32 || bad_key(key) ||
        (ota[0] && strncmp(ota, "https://", 8))) {
        wipe(key, sizeof key);
        reply(fd, "200 OK", "application/json",
              "{\"success\":false,\"error\":\"请填写网络名。密码留空或为 8 到 63 位，OTA 需以 https:// 开头\"}");
        return;
    }
    snprintf(req_ssid, sizeof req_ssid, "%s", ssid);
    snprintf(req_key, sizeof req_key, "%s", key);
    snprintf(req_ota, sizeof req_ota, "%s", ota);
    wipe(key, sizeof key);
    fail_reason[0] = 0;
    cancel = 0;
    release_ap = 0;
    phase = 1;
    uint32_t t = pc_now();
    while (phase < 3 && pc_now() - t < 20000) pc_ms(20);
    if (phase < 3) cancel = 1;
    while ((phase == 1 || phase == 2) && pc_now() - t < 23000) pc_ms(20);
    int ok = phase == 3;
    char msg[96];
    if (ok) snprintf(msg, sizeof msg, "{\"success\":true}");
    else snprintf(msg, sizeof msg, "{\"success\":false,\"error\":\"%.40s\"}",
                  fail_reason[0] ? fail_reason : "连接失败");
    reply(fd, "200 OK", "application/json", msg);
    if (ok) release_ap = 1;
    phase = 0;
    if (!ok) wipe(req_key, sizeof req_key);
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
    char buf[1280];
    int n = 0;
    while (n < (int)sizeof buf - 1) {
        int r = recv(fd, buf + n, sizeof buf - 1 - n, 0);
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
    else if (!strcmp(method, "POST") && !strcmp(path, "/submit")) submit(fd, body ? body : "");
    else if (!strcmp(method, "GET") && captive(path)) redirect(fd);
    else if (!strcmp(method, "GET")) reply(fd, "200 OK", "text/html; charset=utf-8", page);
    else reply(fd, "404 Not Found", "text/plain", "not found");
}
static void portal_task(void *arg)
{
    (void)arg;
    alive = 1;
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
        return;
    }
    struct timeval tv = {3, 0};
    listen_fd = fd;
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
        client_io(c);
        closesocket(c);
    }
    listen_fd = -1;
    closesocket(fd);
    alive = 0;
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
static int start_ap(void)
{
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
    ap.security = WIFI_SECURITY_NONE;
    ap.max_con = 2;
    ap.disable_dns_server = 0;
    if (bk_wifi_ap_set_config(&ap) || bk_wifi_ap_start()) return -1;
    if (bk_netif_set_ip4_config(NETIF_IF_AP, &ip)) {
        bk_wifi_ap_stop();
        return -1;
    }
    ap_ch = ap.channel;
    return 0;
}
static void stop_ap_for_join(void)
{
    unsigned before = (unsigned)rtos_get_free_heap_size();
    bk_wifi_ap_stop();
    char line[64];
    snprintf(line, sizeof line, "AP DOWN heap %u -> %u",
             before, (unsigned)rtos_get_free_heap_size());
    pc_log(line);
}
int xz_portal_start(char *name, unsigned cap)
{
    if (running) {
        snprintf(name, cap, "%s", ap_name);
        return 0;
    }
    if (alive) return -1;
    uint8_t m[6] = {0};
    if (bk_wifi_sta_get_mac(m) && bk_wifi_ap_get_mac(m)) return -1;
    snprintf(ap_name, sizeof ap_name, "Xiaozhi-%02X%02X", m[4], m[5]);
    snprintf(name, cap, "%s", ap_name);
    ap_ch = 0;
    if (start_ap()) return -1;
    pc_log("DHCP / 192.168.4.1");
    phase = cancel = release_ap = 0;
    running = 1;
    if (rtos_create_thread(NULL, BEKEN_DEFAULT_WORKER_PRIORITY, "portal",
                           portal_task, 8192, NULL)) {
        running = 0;
        bk_wifi_ap_stop();
        return -1;
    }
    char line[64];
    snprintf(line, sizeof line, "PORTAL / %s / CH %u", ap_name, ap_ch);
    pc_log(line);
    return 0;
}
void xz_portal_stop(void)
{
    running = 0;
    int fd = listen_fd;
    if (fd >= 0) shutdown(fd, SHUT_RDWR);
    bk_wifi_ap_stop();
    pc_log("PORTAL / STOP");
}
int xz_portal_drive(unsigned link, uint32_t now)
{
    if (phase == 1) {
        join_at = now;
        /* SoftAP plus DHCP leaves the CP with about 2KB free, and the STA
         * join then asserts in ke_msg_alloc. Drop the AP before associating. */
        stop_ap_for_join();
        if (rm_join(req_ssid, req_key)) {
            snprintf(fail_reason, sizeof fail_reason, "无法开始连接");
            if (start_ap()) pc_log("AP BACK FAIL");
            else pc_log("AP BACK");
            phase = 4;
        } else phase = 2;
    } else if (phase == 2 && (cancel || link == RM_WIFI_FAIL || now - join_at > 20000)) {
        rm_leave();
        if (!fail_reason[0]) snprintf(fail_reason, sizeof fail_reason, "连接失败");
        if (start_ap()) pc_log("AP BACK FAIL");
        else pc_log("AP BACK");
        phase = 4;
    } else if (phase == 2 && link == RM_WIFI_UP) {
        snprintf(got_ssid, sizeof got_ssid, "%s", req_ssid);
        snprintf(got_key, sizeof got_key, "%s", req_key);
        snprintf(got_ota, sizeof got_ota, "%s", req_ota);
        wipe(req_key, sizeof req_key);
        phase = 3;
        return 1;
    }
    return 0;
}
void xz_portal_creds(char *ssid, unsigned ssid_n, char *key, unsigned key_n,
                     char *ota, unsigned ota_n)
{
    snprintf(ssid, ssid_n, "%s", got_ssid);
    snprintf(key, key_n, "%s", got_key);
    snprintf(ota, ota_n, "%s", got_ota);
    wipe(got_key, sizeof got_key);
}
int xz_portal_release(void)
{
    int ready = release_ap;
    if (ready) release_ap = 0;
    return ready;
}
