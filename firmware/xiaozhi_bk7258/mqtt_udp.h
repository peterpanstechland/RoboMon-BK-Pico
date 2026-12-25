/* Device half of Xiaozhi MQTT 3.1.1 + AES-CTR UDP. Included from voice.c so
 * the image stays one translation unit. Credentials stay in these buffers
 * for reconnect and are wiped when config mode starts. Never log them. */
/* voice.c already included bk_ssl.h through bk_websocket_client.h.
 * That SDK header has no include guard, so including it again redefines
 * every TLS type. Socket macros from that include are cleared around
 * mbedtls, then lwip puts them back for the calls below. */
#ifdef read
#undef read
#endif
#ifdef write
#undef write
#endif
#ifdef close
#undef close
#endif
#ifdef send
#undef send
#endif
#ifdef recv
#undef recv
#endif
#ifdef connect
#undef connect
#endif
#ifdef socket
#undef socket
#endif
#ifdef select
#undef select
#endif
#ifdef ioctl
#undef ioctl
#endif
#ifdef fcntl
#undef fcntl
#endif
#ifdef accept
#undef accept
#endif
#ifdef bind
#undef bind
#endif
#ifdef listen
#undef listen
#endif
#include "aes_ctr.h"
#include <stdio.h>
#include <lwip/sockets.h>
#include <lwip/inet.h>
#include <lwip/netdb.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

extern int _ssl_tcp_connect(transport_bk_tls_t *ssl, const char *host, int port, int timeout_ms);
extern int _ssl_tcp_read(transport_bk_tls_t *ssl, char *buffer, int len, int timeout_ms);
extern int _ssl_tcp_write(transport_bk_tls_t *ssl, const char *buffer, int len, int timeout_ms);
static const char *field(cJSON *o, const char *name);

static transport_bk_tls_t *mq;
static int mq_plain, mq_wanted, mq_keep = 240, mq_announced;
static int udp_fd = -1, aes_on, saw_connack, saw_suback, connack_rc, udp_new_stream;
static unsigned rx_n, last_rx, last_ping, remote_seq, local_seq;
static uint8_t aes_rk[176];
static uint8_t rx[4096], tx[1280], nonce_template[16];
static char mq_host[96], mq_id[160], mq_user[128], mq_pass[128], mq_pub[128], mq_sub[192];

static void mq_wipe(volatile char *p, unsigned n) { while (n--) *p++ = 0; }

static int xz_mqtt_up(void) { return mq && connected; }
static int xz_mqtt_wanted(void) { return mq_wanted; }

static void xz_mqtt_forget(void)
{
    mq_wipe(mq_pass, sizeof mq_pass);
    mq_wipe(mq_user, sizeof mq_user);
    mq_host[0] = mq_id[0] = mq_pub[0] = mq_sub[0] = 0;
    mq_wanted = 0;
}

static int copy_fit(char *dst, unsigned cap, const char *src)
{
    unsigned n;
    if (!src || !src[0]) { dst[0] = 0; return 0; }
    n = strlen(src);
    if (n >= cap) { dst[0] = 0; return 0; }
    memcpy(dst, src, n + 1);
    return 1;
}

static int xz_mqtt_offer(cJSON *m)
{
    cJSON *keep;
    mq_wanted = 0;
    if (!cJSON_IsObject(m)) return 0;
    if (!copy_fit(mq_host, sizeof mq_host, field(m, "endpoint"))) return 0;
    if (!copy_fit(mq_id, sizeof mq_id, field(m, "client_id"))) return 0;
    if (!copy_fit(mq_user, sizeof mq_user, field(m, "username"))) return 0;
    if (!copy_fit(mq_pass, sizeof mq_pass, field(m, "password"))) return 0;
    if (!copy_fit(mq_pub, sizeof mq_pub, field(m, "publish_topic"))) return 0;
    if (!copy_fit(mq_sub, sizeof mq_sub, field(m, "subscribe_topic"))) return 0;
    keep = cJSON_GetObjectItemCaseSensitive(m, "keepalive");
    mq_keep = cJSON_IsNumber(keep) && keep->valueint >= 15 && keep->valueint <= 3600
        ? keep->valueint : 240;
    mq_wanted = 1;
    return 1;
}

static int mqtt_endpoint(char *host, unsigned cap, int *port, int *plain)
{
    const char *s = mq_host, *colon;
    int tls = 1, p, n;
    if (!strncmp(s, "mqtt://", 7)) { tls = 0; s += 7; }
    else if (!strncmp(s, "mqtts://", 8)) { tls = 1; s += 8; }
    if (!*s) return -1;
    colon = strrchr(s, ':');
    p = tls ? 8883 : 1883;
    if (colon && colon != s && colon[1] && !strchr(colon + 1, ':')) {
        char *end = NULL;
        long v = strtol(colon + 1, &end, 10);
        if (!end || *end || v <= 0 || v > 65535) return -1;
        p = (int)v;
        n = (int)(colon - s);
    } else n = (int)strlen(s);
    if (n <= 0 || (unsigned)n >= cap) return -1;
    memcpy(host, s, n);
    host[n] = 0;
    if (p == 1883) tls = 0;
    *port = p;
    *plain = !tls;
    return 0;
}

static int mqtt_send(const uint8_t *p, int n)
{
    int off = 0;
    while (off < n) {
        int w = mq_plain ? _ssl_tcp_write(mq, (const char *)p + off, n - off, 8000)
                         : _ssl_write(mq, (const char *)p + off, n - off, 8000);
        if (w <= 0) return -1;
        off += w;
    }
    return 0;
}

static int mqtt_recv_some(int timeout_ms)
{
    int room, r;
    if (!mq || rx_n >= sizeof rx) return -1;
    room = (int)(sizeof rx - rx_n);
    r = mq_plain ? _ssl_tcp_read(mq, (char *)rx + rx_n, room, timeout_ms)
                 : _ssl_read(mq, (char *)rx + rx_n, room, timeout_ms);
    if (r > 0) { rx_n += (unsigned)r; last_rx = pc_now(); }
    return r;
}

static int mqtt_rl(uint8_t *d, int first, int rl)
{
    int i = 1;
    d[0] = (uint8_t)first;
    do {
        uint8_t b = (uint8_t)(rl & 0x7f);
        rl >>= 7;
        if (rl) b |= 0x80;
        d[i++] = b;
    } while (rl && i < 5);
    return i;
}

static int enqueue(int type, const void *data, int n, uint32_t seq)
{
    unsigned h;
    Packet *p;
    if (n <= 0 || n > MTU) return -1;
    h = head;
    if (h - tail >= Q) { overflow = 1; return -1; }
    p = queue + h % Q;
    p->len = (unsigned)n;
    p->type = (unsigned)type;
    p->seq = seq;
    memcpy(p->data, data, n);
    p->data[n] = 0;
    head = h + 1;
    return 0;
}

static int hex16(const char *s, uint8_t out[16])
{
    int i;
    if (!s) return -1;
    for (i = 0; i < 16; i++) {
        char a = s[2 * i], b = s[2 * i + 1];
        int hi = a >= '0' && a <= '9' ? a - '0' : a >= 'a' && a <= 'f' ? a - 'a' + 10
            : a >= 'A' && a <= 'F' ? a - 'A' + 10 : -1;
        int lo = b >= '0' && b <= '9' ? b - '0' : b >= 'a' && b <= 'f' ? b - 'a' + 10
            : b >= 'A' && b <= 'F' ? b - 'A' + 10 : -1;
        if (hi < 0 || lo < 0) return -1;
        out[i] = (uint8_t)((hi << 4) | lo);
    }
    return s[32] ? -1 : 0;
}

static void udp_close(void)
{
    if (udp_fd >= 0) { lwip_close(udp_fd); udp_fd = -1; }
    if (aes_on) { memset(aes_rk, 0, sizeof aes_rk); aes_on = 0; }
    remote_seq = local_seq = 0;
    udp_new_stream = 0;
}

static void xz_udp_new_stream(void) { udp_new_stream = 1; }

static int xz_udp_open(cJSON *root)
{
    cJSON *udp = cJSON_GetObjectItemCaseSensitive(root, "udp");
    cJSON *feat = cJSON_GetObjectItemCaseSensitive(root, "features");
    cJSON *probe = feat ? cJSON_GetObjectItemCaseSensitive(feat, "udp_probe") : NULL;
    cJSON *port;
    const char *server, *key, *nonce;
    uint8_t raw_key[16];
    struct hostent *he;
    struct sockaddr_in addr;
    int fd, one = 1, p;
    if (cJSON_IsTrue(probe)) pc_log("UDP / LEGACY");
    if (!cJSON_IsObject(udp)) return -1;
    server = field(udp, "server");
    key = field(udp, "key");
    nonce = field(udp, "nonce");
    port = cJSON_GetObjectItemCaseSensitive(udp, "port");
    if (!server[0] || !cJSON_IsNumber(port)) return -1;
    p = port->valueint;
    if (p <= 0 || p > 65535 || hex16(key, raw_key) || hex16(nonce, nonce_template)) return -1;
    he = gethostbyname(server);
    if (!he || !he->h_addr || he->h_length < 4) {
        mq_wipe((volatile char *)raw_key, sizeof raw_key);
        return -1;
    }
    fd = lwip_socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        mq_wipe((volatile char *)raw_key, sizeof raw_key);
        return -1;
    }
    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)p);
    memcpy(&addr.sin_addr, he->h_addr, 4);
    if (lwip_connect(fd, (struct sockaddr *)&addr, sizeof addr)) {
        lwip_close(fd);
        mq_wipe((volatile char *)raw_key, sizeof raw_key);
        return -1;
    }
    lwip_ioctl(fd, FIONBIO, &one);
    udp_close();
    xz_aes_setkey(aes_rk, raw_key);
    aes_on = 1;
    udp_fd = fd;
    remote_seq = local_seq = 0;
    mq_wipe((volatile char *)raw_key, sizeof raw_key);
    return 0;
}

static int on_publish(uint8_t ctrl, uint8_t *body, int len)
{
    int qos = (ctrl >> 1) & 3, tlen, off, plen;
    char tmp[MTU + 1];
    cJSON *j;
    cJSON *tp;
    if (len < 2) return -1;
    tlen = (body[0] << 8) | body[1];
    off = 2 + tlen;
    if (tlen < 0 || off > len) return -1;
    if (qos) {
        if (off + 2 > len) return -1;
        if (qos == 1) {
            uint8_t ack[4] = { 0x40, 2, body[off], body[off + 1] };
            if (mqtt_send(ack, 4)) return -1;
        }
        off += 2;
    }
    plen = len - off;
    if (plen <= 0 || plen > MTU) return 0;
    memcpy(tmp, body + off, plen);
    tmp[plen] = 0;
    j = cJSON_Parse(tmp);
    if (!j) { pc_log("MQTT / BAD JSON"); return 0; }
    tp = cJSON_GetObjectItemCaseSensitive(j, "type");
    if (cJSON_IsString(tp) && tp->valuestring && !strcmp(tp->valuestring, "hello")) {
        /* Ignore late or unsolicited control responses. */
        if (!hello_at) { cJSON_Delete(j); return 0; }
        int opened = xz_udp_open(j);
        cJSON_Delete(j);
        if (opened) { pc_log("UDP / OPEN FAILED"); return -1; }
        pc_log("UDP / OPEN");
    } else cJSON_Delete(j);
    return enqueue(1, tmp, plen, 0);
}

static int on_ctrl(uint8_t ctrl, uint8_t *body, int len)
{
    int type = ctrl >> 4;
    if (type == 2) {
        if (len < 2) return -1;
        connack_rc = body[1];
        saw_connack = 1;
        return 0;
    }
    if (type == 9) {
        if (len >= 3 && body[2] == 0x80) return -1;
        saw_suback = 1;
        return 0;
    }
    if (type == 3) return on_publish(ctrl, body, len);
    if (type == 14) return -1;
    return 0;
}

static int mqtt_take(void)
{
    while (rx_n >= 2) {
        int rl = 0, mul = 1, bytes = 0, i, rc;
        unsigned total, rest;
        for (i = 0; i < 4; i++) {
            int b;
            if (rx_n < (unsigned)(2 + i)) return 0;
            b = rx[1 + i];
            rl += (b & 0x7f) * mul;
            mul *= 128;
            bytes++;
            if (!(b & 0x80)) break;
        }
        if (i == 4 || rl < 0) return -1;
        total = 1u + (unsigned)bytes + (unsigned)rl;
        if (total > sizeof rx) return -1;
        if (rx_n < total) return 0;
        rc = on_ctrl(rx[0], rx + 1 + bytes, rl);
        rest = rx_n - total;
        memmove(rx, rx + total, rest);
        rx_n = rest;
        if (rc) return -1;
    }
    return 0;
}

static int wait_flag(int *flag)
{
    unsigned deadline = pc_now() + 8000;
    while (!*flag) {
        unsigned now = pc_now();
        int r;
        if (now >= deadline) return -1;
        r = mqtt_recv_some((int)(deadline - now));
        if (r <= 0) return -1;
        if (mqtt_take()) return -1;
    }
    return 0;
}

static void xz_mqtt_stop(void)
{
    int was = connected || udp_fd >= 0;
    udp_close();
    if (mq) {
        _ssl_base_close(mq);
        free(mq);
        mq = NULL;
    }
    rx_n = 0;
    connected = 0;
    busy = 0;
    if (was) pc_log("MQTT / DOWN");
}

static int xz_udp_send(const char *opus, int n)
{
    uint8_t pkt[16 + 512], counter[16];
    uint16_t be_len;
    uint32_t be_ts, be_seq;
    int w;
    if (udp_fd < 0 || !aes_on || n <= 0 || n > 512) return -1;
    memcpy(pkt, nonce_template, 16);
    be_len = htons((uint16_t)n);
    /* Local AEC only. This field is a playback reference supplied by
     * the server, not elapsed mic time. There is no reference to echo. */
    be_ts = 0;
    be_seq = htonl(++local_seq);
    memcpy(pkt + 2, &be_len, 2);
    memcpy(pkt + 8, &be_ts, 4);
    memcpy(pkt + 12, &be_seq, 4);
    memcpy(counter, pkt, 16);
    xz_aes_ctr(aes_rk, (const uint8_t *)opus, pkt + 16, (unsigned)n, counter);
    for (int attempt = 0; attempt < 4; attempt++) {
        w = lwip_send(udp_fd, pkt, 16 + n, 0);
        if (w == 16 + n) return n;
        if (w >= 0 || (errno != EAGAIN && errno != EWOULDBLOCK)) break;
        pc_ms(2);
    }
    /* Retryable or permanent loss. The worker counts lost frames separately
     * and closes the link on persistent failure. */
    pc_log("UDP / DROP");
    return 0;
}

static int xz_mqtt_publish(const char *payload, int n)
{
    int tl, rl, h, rc;
    uint8_t *body;
    if (!xz_mqtt_up() || !payload || n <= 0 || n > 900) return -1;
    tl = (int)strlen(mq_pub);
    rl = 2 + tl + n;
    if (rl + 5 > (int)sizeof tx) return -1;
    body = tx + 5;
    body[0] = (uint8_t)(tl >> 8);
    body[1] = (uint8_t)tl;
    memcpy(body + 2, mq_pub, tl);
    memcpy(body + 2 + tl, payload, n);
    h = mqtt_rl(tx, 0x30, rl);
    memmove(tx + h, body, rl);
    rc = mqtt_send(tx, h + rl);
    memset(tx, 0, sizeof tx);
    return rc ? -1 : n;
}

static void udp_drain(void)
{
    uint8_t buf[16 + 1280];
    int n;
    if (udp_fd < 0) return;
    for (;;) {
        uint16_t plen;
        uint32_t seq;
        uint8_t plain[1280], counter[16];
        n = lwip_recv(udp_fd, buf, sizeof buf, 0);
        if (n <= 0) return;
        if (n < 16 || buf[0] != 0x01) continue;
        memcpy(&plen, buf + 2, 2);
        memcpy(&seq, buf + 12, 4);
        plen = ntohs(plen);
        seq = ntohl(seq);
        if ((unsigned)n != 16u + plen || plen > 1280u) continue;
        if (seq <= remote_seq) {
            /* A new reply can start the counter over. A small sequence after
             * a long one is that restart, not a replay of round one. */
            if (!(udp_new_stream && seq < 16 && remote_seq > 16)) continue;
            pc_log("UDP / RESET");
            remote_seq = seq ? seq - 1 : 0;
        }
        udp_new_stream = 0;
        if (remote_seq && seq != remote_seq + 1) pc_log("UDP / GAP");
        memcpy(counter, buf, 16);
        xz_aes_ctr(aes_rk, buf + 16, plain, plen, counter);
        remote_seq = seq;
        enqueue(2, plain, plen, seq);
    }
}

static void xz_mqtt_poll(void)
{
    fd_set rfds;
    struct timeval tv = { 0, 0 };
    int maxfd, ready;
    if (!xz_mqtt_up()) return;
    if (mq->sockfd < 0) { xz_mqtt_stop(); return; }
    FD_ZERO(&rfds);
    FD_SET(mq->sockfd, &rfds);
    maxfd = mq->sockfd;
    if (udp_fd >= 0) {
        FD_SET(udp_fd, &rfds);
        if (udp_fd > maxfd) maxfd = udp_fd;
    }
    ready = lwip_select(maxfd + 1, &rfds, NULL, NULL, &tv);
    if (ready < 0) { xz_mqtt_stop(); return; }
    if (ready > 0 && FD_ISSET(mq->sockfd, &rfds)) {
        int r = mqtt_recv_some(20);
        if (r < 0 || mqtt_take()) { xz_mqtt_stop(); return; }
    }
    if (udp_fd >= 0) udp_drain();
    /* Ping at half the negotiated keepalive. The broker drops the session
     * after about 1.5x with no packet, so stopping at 1x meant a 60s
     * keepalive never sent a ping at all. */
    {
        unsigned now = pc_now();
        unsigned silent = now - last_rx;
        unsigned keep_ms = (unsigned)mq_keep * 1000u;
        unsigned ping_at = keep_ms / 2u;
        if (ping_at < 15000u) ping_at = 15000u;
        if (silent > ping_at && now - last_ping > ping_at) {
            uint8_t ping[2] = { 0xc0, 0x00 };
            if (mqtt_send(ping, 2)) { xz_mqtt_stop(); return; }
            last_ping = now;
        }
        if (silent > keep_ms + keep_ms / 2u) xz_mqtt_stop();
    }
}
#ifdef read
#undef read
#endif
#ifdef write
#undef write
#endif
#ifdef close
#undef close
#endif
#ifdef send
#undef send
#endif
#ifdef recv
#undef recv
#endif
#ifdef connect
#undef connect
#endif
#ifdef socket
#undef socket
#endif
#ifdef select
#undef select
#endif
#ifdef ioctl
#undef ioctl
#endif
#ifdef fcntl
#undef fcntl
#endif
#ifdef accept
#undef accept
#endif
#ifdef bind
#undef bind
#endif
#ifdef listen
#undef listen
#endif

static int xz_mqtt_start(void)
{
    char host[96];
    int port = 0, plain = 0, h, rl, tl, ul, pl;
    uint8_t *body;
    if (xz_mqtt_up()) return 0;
    xz_mqtt_stop();
    if (!mq_wanted || mqtt_endpoint(host, sizeof host, &port, &plain)) return -1;
    mq = calloc(1, sizeof *mq);
    if (!mq) return -1;
    mq->sockfd = -1;
    mq_plain = plain;
    rx_n = saw_connack = saw_suback = connack_rc = 0;
    if (plain ? _ssl_tcp_connect(mq, host, port, 12000)
              : _ssl_connect(mq, host, port, 12000)) {
        xz_mqtt_stop();
        pc_log(plain ? "MQTT / PLAIN FAIL" : "MQTT / TLS FAIL");
        return -1;
    }
    tl = (int)strlen(mq_id);
    ul = (int)strlen(mq_user);
    pl = (int)strlen(mq_pass);
    rl = 10 + 2 + tl + 2 + ul + 2 + pl;
    body = tx + 5;
    body[0] = 0; body[1] = 4; memcpy(body + 2, "MQTT", 4);
    body[6] = 4;
    body[7] = 0xc2;
    body[8] = (uint8_t)(mq_keep >> 8);
    body[9] = (uint8_t)mq_keep;
    body[10] = (uint8_t)(tl >> 8); body[11] = (uint8_t)tl;
    memcpy(body + 12, mq_id, tl);
    body[12 + tl] = (uint8_t)(ul >> 8); body[13 + tl] = (uint8_t)ul;
    memcpy(body + 14 + tl, mq_user, ul);
    body[14 + tl + ul] = (uint8_t)(pl >> 8); body[15 + tl + ul] = (uint8_t)pl;
    memcpy(body + 16 + tl + ul, mq_pass, pl);
    h = mqtt_rl(tx, 0x10, rl);
    memmove(tx + h, body, rl);
    if (mqtt_send(tx, h + rl)) {
        memset(tx, 0, sizeof tx);
        xz_mqtt_stop();
        pc_log("MQTT / SEND FAIL");
        return -1;
    }
    memset(tx, 0, sizeof tx);
    if (wait_flag(&saw_connack)) {
        xz_mqtt_stop();
        pc_log("MQTT / NO CONNACK");
        return -1;
    }
    if (connack_rc) {
        xz_mqtt_stop();
        pc_log("MQTT / DENIED");
        return -1;
    }
    tl = (int)strlen(mq_sub);
    rl = 2 + 2 + tl + 1;
    body = tx + 5;
    body[0] = 0; body[1] = 1;
    body[2] = (uint8_t)(tl >> 8); body[3] = (uint8_t)tl;
    memcpy(body + 4, mq_sub, tl);
    body[4 + tl] = 0;
    h = mqtt_rl(tx, 0x82, rl);
    memmove(tx + h, body, rl);
    if (mqtt_send(tx, h + rl) || wait_flag(&saw_suback)) {
        memset(tx, 0, sizeof tx);
        xz_mqtt_stop();
        pc_log("MQTT / SUB FAIL");
        return -1;
    }
    memset(tx, 0, sizeof tx);
    last_rx = last_ping = pc_now();
    connected = 1;
    busy = 1;
    pc_log(plain ? "MQTT / PLAIN" : "MQTT / TLS");
    if (!mq_announced) {
        char line[24];
        snprintf(line, sizeof line, "MQTT / KEEP %d", mq_keep);
        pc_log(line);
        mq_announced = 1;
    }
    return 0;
}
