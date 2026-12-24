/* Included once by the voice worker. Only that task owns the station,
 * credential blobs and service sessions. The LCD reads a redacted copy. */
#pragma once
#ifndef XZ_NET_TEST
#include <driver/trng.h>
#endif
static NetworkView network;
static WifiProfile candidate;
static bool replacing, can_join, close_after_scan;
static unsigned deadline, reconnect_at, next_status;
static int scan_request; /* 1 list, 2 phone, 3 reconnect */
static const char wifi_name[] = "xz_net_v2";

static void publish_network(void)
{
    ++network.generation;
    network_dirty = true;
}

static void network_sync(void)
{
    if (network_dirty && !atomic_flag_test_and_set(&network_guard)) {
        published_net = network;
        atomic_flag_clear(&network_guard);
        network_dirty = false;
    }
}

static bool read_profile(WifiProfile *profile)
{
    memset(profile, 0, sizeof *profile);
    int n = bk_get_env_enhance(wifi_name, profile, sizeof *profile);
    if (n == 0) {
        env_get("wifi_ssid", profile->ssid, sizeof profile->ssid);
        env_get("wifi_key", profile->key, sizeof profile->key);
        env_get("ota_url", profile->url, sizeof profile->url);
    } else if (n != sizeof *profile) return false;
    return memchr(profile->ssid, 0, sizeof profile->ssid) &&
           memchr(profile->key, 0, sizeof profile->key) &&
           memchr(profile->url, 0, sizeof profile->url) &&
           valid_wifi(profile->ssid, profile->key, profile->url);
}

/* A single record prevents mixing a new SSID with the old password. */
static bool store_profile(const WifiProfile *profile)
{
    if (bk_set_env_enhance(wifi_name, profile, sizeof *profile) != EF_NO_ERR ||
        bk_save_env() != EF_NO_ERR) return false;
    WifiProfile readback = {0};
    int n = bk_get_env_enhance(wifi_name, &readback, sizeof readback);
    bool ok = n == sizeof readback && !memcmp(&readback, profile, sizeof readback);
    scrub(&readback, sizeof readback);
    if (ok) {
        ef_del_env("wifi_key");
        ef_del_env("wifi_ssid");
        ef_del_env("ota_url");
    }
    return ok;
}

static void network_init(void)
{
    network.saved = read_profile(&candidate);
    if (network.saved)
        strcpy(network.ssid, candidate.ssid);
    scrub(&candidate, sizeof candidate);
    /* Reusing an old install's credentials always needs local confirmation.
     * Profiles selected on this UI opt in to reconnect on the next boot. */
    char enabled[3];
    env_get("xz_rejoin", enabled, sizeof enabled);
    network.state = network.saved ? NW_SAVED : NW_IDLE;
    can_join = network.saved && !strcmp(enabled, "1");
    if (can_join) scan_request = 3;
    publish_network();
}

static void clear_phone(void)
{
    if (network.state == NW_PHONE || xz_portal_running()) xz_portal_stop();
    scrub(network.secret, sizeof network.secret);
    network.ap[0] = 0;
    network.seconds = 0;
}

static void service_reset(void)
{
    conversation = false;
    stop_audio();
    hold_clear(1);
    if (xz_mqtt_wanted() || xz_mqtt_up()) xz_mqtt_stop();
    else if (busy && ws) websocket_client_destroy(ws);
    xz_mqtt_forget();
    connected = 0;
    sid[0] = 0;
    tail = head;
    ota_ready = act_wait = 0;
    ws_url[0] = 0;
    scrub(ws_token, sizeof ws_token);
    pin_text("");
    ota_next = 0;
}

static void network_stop(void)
{
    service_reset();
    clear_phone();
    rm_leave();
    scan_request = 0;
    can_join = replacing = false;
    reconnect_at = 0;
    network.wifi_mode = 0;
    network.ip[0] = 0;
    network.attempt = 0;
    network.state = network.saved ? NW_SAVED : NW_IDLE;
    scrub(&candidate, sizeof candidate);
    close_after_scan = rm_ap_count() < 0;
    publish_network();
}

static void failed_join(void)
{
    rm_leave();
    scrub(&candidate, sizeof candidate);
    if (!replacing && can_join && network.attempt < 3) {
        network.state = NW_RETRY;
        reconnect_at = pc_now() + (network.attempt <= 1 ? 2500 : 6500);
    } else {
        network.state = NW_FAIL;
        can_join = false;
    }
    replacing = false;
    publish_network();
}

static void start_join(bool fresh)
{
    replacing = fresh;
    reconnect_at = 0;
    scan_request = 0;
    network.state = NW_JOIN;
    ++network.attempt;
    publish_network();
    if ((!fresh && !read_profile(&candidate)) || rm_join(candidate.ssid, candidate.key)) {
        failed_join();
        return;
    }
    deadline = pc_now() + 20000;
}

static void show_phone(void)
{
    static const char symbols[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    uint8_t data[12];
    network.state = NW_FAIL;
    if (!bk_fill_rand(data, sizeof data)) {
        for (unsigned i = 0; i < sizeof data; ++i) network.secret[i] = symbols[data[i] & 31];
        network.secret[12] = 0;
        scrub(data, sizeof data);
        if (!xz_portal_start(network.ap, sizeof network.ap, network.secret)) {
            network.state = NW_PHONE;
            network.seconds = 180;
            next_status = pc_now();
            deadline = next_status + 180000;
        }
    }
    if (network.state != NW_PHONE) clear_phone();
    publish_network();
}

static bool net_command(const Command *cmd)
{
    const char *op = cmd->op;
    if (strcmp(op,"scan") && strcmp(op,"config") && strcmp(op,"wifi") &&
        strcmp(op,"rejoin") && strcmp(op,"leave") && strcmp(op,"forget")) return false;
    if (speaking || listening || waiting_at) return true;
    if (!strcmp(op,"wifi") && (!valid_wifi(cmd->param,cmd->key,"") || rm_ap_count() < 0))
        return true;
    network_stop();
    if (!strcmp(op,"leave")) return true;
    if (!strcmp(op,"forget")) {
        WifiProfile empty = {0};
        if (store_profile(&empty)) {
            network.saved = false;
            network.ssid[0] = 0;
            network.state = NW_ERASED;
            env_put("xz_rejoin","0");
        } else network.state = NW_STORE_ERR;
        publish_network();
    } else if (!strcmp(op,"wifi")) {
        if (network.saved && read_profile(&candidate))
            memcpy(ota_url, candidate.url, sizeof ota_url);
        scrub(&candidate, sizeof candidate);
        strcpy(candidate.ssid, cmd->param);
        strcpy(candidate.key, cmd->key);
        if (network.saved) strcpy(candidate.url, ota_url);
        start_join(true);
    } else if (!strcmp(op,"rejoin")) {
        if (network.saved) {
            can_join = true;
            scan_request = 3;
        }
    } else {
        network.state = NW_SCAN;
        network.count = 0;
        close_after_scan = false;
        scan_request = !strcmp(op,"config") ? 2 : 1;
        if (rm_ap_count() >= 0) rm_scan();
        publish_network();
    }
    network_sync();
    return true;
}

static void network_poll(unsigned link, uint32_t now)
{
    if (close_after_scan && rm_ap_count() >= 0) close_after_scan = false;
    if (scan_request && rm_ap_count() >= 0 && !xz_portal_running()) {
        int action = scan_request;
        scan_request = 0;
        if (action == 3) start_join(false);
        else if (action == 2) show_phone();
        else {
            network.count = rm_ap_count();
            if (network.count > 24) network.count = 24;
            for (unsigned i = 0; i < network.count; ++i) {
                Network *ap = network.list + i;
                snprintf(ap->name, sizeof ap->name, "%s", rm_ap_name(i));
                ap->rssi = rm_ap_rssi(i);
                ap->auth = rm_ap_auth(i) != WIFI_SECURITY_NONE;
            }
            network.state = NW_LIST;
            publish_network();
        }
    } else if (network.state == NW_PHONE) {
        if (xz_portal_take(&candidate)) {
            clear_phone();
            start_join(true);
        } else if (!xz_portal_running() || expired(now,deadline)) {
            clear_phone();
            network.state = NW_EXPIRED;
            publish_network();
        } else if (expired(now,next_status)) {
            network.seconds = (deadline-now+999)/1000;
            next_status = now + 1000;
            publish_network();
        }
    } else if (network.state == NW_JOIN) {
        if (link == RM_WIFI_UP) {
            bool saved = !replacing || store_profile(&candidate);
            strcpy(ota_url,candidate.url);
            if (saved) {
                strcpy(network.ssid,candidate.ssid);
                network.saved = true;
                char enabled[3];
                env_get("xz_rejoin",enabled,sizeof enabled);
                if (strcmp(enabled,"1")) env_put("xz_rejoin","1");
            }
            netif_ip4_config_t ip = {0};
            if (!bk_netif_get_ip4_config(NETIF_IF_STA, &ip))
                snprintf(network.ip, sizeof network.ip, "%.15s", ip.ip);
#ifndef XZ_NET_TEST
            /* Query only after station creation. This is an SDK support
             * indication, not a measured bitrate or per-frame PHY mode. */
            uint8_t mode = 0;
            if (bk_wifi_get_support_wifi_mode(&mode)==BK_OK && mode<=2)
                network.wifi_mode = mode;
#endif
            network.attempt = 0;
            network.state = saved ? NW_UP : NW_STORE_ERR;
            can_join = saved;
            replacing = false;
            scrub(&candidate,sizeof candidate);
            publish_network();
            pc_log(saved ? "WIFI / PROFILE OK" : "WIFI / SAVE FAILED");
        } else if (link == RM_WIFI_FAIL || expired(now,deadline)) failed_join();
    } else if (network.state == NW_UP && link != RM_WIFI_UP) {
        service_reset();
        network.wifi_mode = 0;
        network.ip[0] = 0;
        network.attempt = 0;
        failed_join();
    } else if (network.state == NW_RETRY && expired(now,reconnect_at)) start_join(false);
    network_sync();
}
