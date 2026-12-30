/*
 * z39webd - device-side helper daemon for ZX297520 / MZ805 MiFi devices: JSON HTTP APIs, standalone web console and remote control
 * Copyright (C) punguin-32k 2010~2028
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Affero General Public License as published
 * by the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Affero General Public License for more details.
 *
 * You should have received a copy of the GNU Affero General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * Contact us at punguin2023@163.com
 */
#include "z39.h"

/* Remote-control configuration helpers.
 *
 * The backend is selected by the -o/--optimize profile:
 *  - szxf (-o szxf): /bin/terminal_mgmt driven by
 *      terminal_mgmt_enable, TM_SERVER_NAME, URI_FIELD, TM_SERVER_PORT
 *    (started by /etc/rc when enabled; adopted by the pty supervisor).
 *  - remo (-o remo): the REMO DM service. Three firmware generations exist:
 *      A / remo-a (early, e.g. R1869X / zte_ufi): DM is a thread inside
 *        zte_ufi reading remo_dm_main_enable; it starts unless the value is
 *        "1" (default 0 means running). remo_dm_switch is not referenced by
 *        the binary. DM message queue key 5468.
 *      B / remo-b (middle, e.g. MZ32S / zte_mifi with libremo_* and
 *        /bin/remo_fota_se): entry thread still gated by
 *        remo_dm_main_enable != "1", and the DM main loop additionally stops
 *        when remo_dm_switch == "0" ([REMO_dm] ... dm switch is off); empty
 *        or missing switch means running. DM message queue key 5469.
 *        Host/path/port must all be non-empty or server address init fails.
 *      C / remo-c (late, e.g. MZ32W / zte_mifi with /bin/guanghetong_ftse,
 *        [GUANGHETONG] DM logs): entry thread gate is still
 *        remo_dm_main_enable != "1", but remo_dm_switch is read and ignored;
 *        reporting is blocked only when remo_dm_disable == "1". Server
 *        address init validates zte_wifi_pwd against
 *        MD5("xinxun"+host+"xinxun"+path+"xinxun"+port+"566") (uppercase hex);
 *        any empty field or length/MD5 mismatch falls back to the built-in
 *        host/path/port 80 instead of failing. Variants without the built-in
 *        DM engine (e.g. MZ32W mqtt, libght_*, external remo_dm_main only)
 *        share the same NV keys. DM message queue key 5469.
 *    The generation is detected from host binary markers; -o remo-a / remo-b
 *    / remo-c force a generation when needed. host/path/port are shared and
 *    changes take effect after a reboot.
 *
 *  - REMO MQTT (optional, detected by client files such as /bin/remo_mqtt_dev,
 *    remo_mqtt, xinxun_mqtt_*, ght_mqtt_dev_xxzl, ctiot_mqtt_client or
 *    libmqtt_client.so): configuration lives in remo_mqtt_request_host / port
 *    / username / password, remo_mqtt_report_time, remo_mqtt_table_first /
 *    loop. The remote_mqtt_dev client reads NV only at startup and keeps a
 *    server connection for report/get/set topics. Note that the stock /etc/rc
 *    starts /bin/remo_mqtt_dev unconditionally when remo_mqtt_dev_enable != 1,
 *    and writing 1 makes rc look for /mnt/userdata/bin/remo_mqtt_dev (missing
 *    on these firmwares -> nv reset + reboot), so those NV enable keys are
 *    never used as an on/off switch. Instead z39webd stores the on/off choice
 *    in /etc_rw/z39_mqtt.conf (enabled=0/1), stops/starts the client itself
 *    (restart applies new NV immediately) and kills it at boot when disabled.
 *
 *  - REMO secondary authentication (optional, detected by client files such as
 *    /bin/xinxun_auth, xinxun_auth_zk): reads xinxun_auth_switch at startup
 *    (only the exact value "0" makes the client exit; empty/missing means
 *    enabled), auth_custom_host, auth_custom_path and the active slot's MAC
 *    whitelist auth_whitelist<remo_uicc_sim> (semicolon-separated 17-char
 *    MACs). Once a token is fetched the client sets auth_local_switch=1 and
 *    inserts iptables/ip6tables MAC DROP rules for every connected client not
 *    in the whitelist (secondary-auth portal interception). Saving writes the
 *    NV keys, resets auth_local_switch=0, removes the client's MAC DROP rules
 *    and restarts the client (when enabled). xinxun_auth_enable /
 *    xinxun_auth_zk_enable are never touched: /etc/rc checks
 *    /mnt/userdata/bin/xinxun_auth when they are 1 and resets + reboots when
 *    the file is missing, while the default branch always starts the client
 *    and the client itself exits on xinxun_auth_switch=0.
 *
 *  - REMO FOTA (optional, only with -o remo; detected by service files such
 *    as /bin/remo_fota_se on middle firmware and /bin/guanghetong_ftse on
 *    late firmware, where /etc/rc renamed the service but kept the old
 *    remo_fota_se_enable key; ght_* / guanghetong_* service names are also
 *    accepted). The service reads fota_request_host / fota_request_port at
 *    startup (either empty falls back to the built-in server) and reacts to
 *    SysV queue 5463 commands, updating fota_current_upgrade_state /
 *    fota_new_version_state / fota_upgrade_selector. Upgrade settings live
 *    in fota_updateMode (1 auto-check on / 0 off), fota_updateIntervalDay
 *    (days) and fota_allowRoamingUpdate (0/1). Saving writes the NV keys and
 *    nv save; because the service reads host/port only at startup and
 *    zte_mifi watches its process every 60s (rebooting when it disappears),
 *    the service is never killed here and server changes apply after a
 *    device reboot (same as the stock OTA page). remo_fota_se_enable /
 *    fota_dm_enable / remo_fota_watchdog_enable are never touched: /etc/rc
 *    checks /mnt/userdata/bin/<service> when they are 1 and resets +
 *    reboots when missing, while the default branch always starts it.
 *
 *  - qrzl (-o qrzl): the QRZL cloud-control client, either qrzl_app (normal
 *    devices, e.g. MZ805 /mnt/oem/bin/qrzl_app, DL801 /mnt/oem/bin/qrzl_app,
 *    DZ801 /bin/qrzl_app) or qrzl_vsim (cloud SIM devices, e.g. MZ804
 *    /mnt/oem/bin/qrzl_vsim). Only the NV keys actually referenced by the
 *    installed binary are exposed and written (capability scan); jh_* keys
 *    and other non-QRZL components are never touched:
 *      qrzl_cloud_protocol_type          cloud protocol (MZ805: NONE/MQTT;
 *                                        DZ801: HTTP/MQTT/XLX/HMM_MQTT/
 *                                        QC_HTTP_POST/CS_HTTP)
 *      qrzl_cloud_http_request_type      DZ801 HTTP platform type
 *      qrzl_cloud_http_path              DZ801 HTTP request path
 *      qrzl_cloud_request_interval_time  DZ801 request interval (s, 0 -> 300)
 *      qrzl_cloud_http_cs_result_path    DZ801 CS_HTTP result path
 *      qrzl_cloud_mqtt_type              DZ801 MQTT_TYPE_1 / KY
 *      qrzl_cloud_mqtt_server / username / password   DZ801 broker settings
 *      vsim_cloud_ip / vsim_cloud_port   qrzl_vsim cloud SIM server
 *                                        (default dmp.momi-iot.com:80)
 *      qrzl_cloud_authentic_switch       secondary-auth / portal switch
 *      qrzl_user_net_disconn             disconnect client network switch
 *      qrzl_lte_band_auto_switch         automatic band switching
 *      qrzl_limit_down_speed / qrzl_limit_up_speed    tc rate limits (Kbps)
 *      qrzl_ota_check_update_status_url  OEM OTA check URL
 *    The device control endpoint http://devcontrol.szqrzl.com/api/device_push/
 *    status is hard-coded in every variant and cannot be changed through NV;
 *    qrzl_cloud_protocol_type only controls the business cloud thread.
 *    The programs read NV at startup. Because stock /etc/rc starts them
 *    unconditionally on some variants (or not at all, e.g. MZ805) and there
 *    is no stock enable key, the on/off choice lives in /etc_rw/z39_qrzl.conf
 *    (enabled=1/0; file absent keeps the stock boot behaviour). Saving writes
 *    NV + nv save, records the state, stops the running program and starts it
 *    again when enabled; at boot the saved state is enforced after a delay
 *    (kill when disabled after 15 s -- killing earlier right after boot makes
 *    MZ805 reboot repeatedly; start after 8 s when enabled and not running yet).
 *    The configurable field set is the union of the QRZL template NV keys
 *    present in this firmware and the keys referenced by the installed
 *    qrzl_app/qrzl_vsim binary; having qrzl_cloud_protocol_type exposes the
 *    whole protocol / report-type / HTTP / MQTT group.
 *
 *  - alk (-o alk): the ALK cloud-control client /bin/iccid_check. Two kinds
 *    of firmwares exist:
 *      NV-configured (e.g. MZ803 v2.1): the program reads its HTTP server and
 *        API paths with nv_get_item("ro", ...) -- alk_serverhost,
 *        alk_serverport, alk_servertport and alk_serverpath1..9. Only path1..
 *        4 are used by the stock binary (1 findConfig, 2 deviceState, 3
 *        uploadDeviceInfo, 4 flowUpload); path5..9 exist in the helper but
 *        are not called. Those keys live in the "ro" NV namespace, which is
 *        distinct from the "cfg" namespace used by /bin/nv get/set: writing
 *        them requires the NV service message-queue protocol (key 4134,
 *        op 1 set / op 6 commit) implemented below, otherwise /bin/nv set
 *        would add a cfg override that iccid_check never reads.
 *      hard-coded (e.g. MZ803 V3.0-YT-135): the server URL (and Basic auth
 *        credentials) are compiled into iccid_check, e.g.
 *        http://aleka.api.sentry.bs-iot.com/v1/startup_event, and no alk_*
 *        server NV keys exist. The page only extracts and shows that URL
 *        (read-only) and lets the user enable / disable the program.
 *    Both variants gate themselves at startup on ro NV factory_flag != "0"
 *    and test_flag != "1"; those flags are left untouched. The stock /etc/rc
 *    starts iccid_check unconditionally and there is no stock enable key, so
 *    the on/off choice lives in /etc_rw/z39_alk.conf (enabled=1/0; absent
 *    keeps stock boot behaviour). Saving writes the selected ro NV keys and
 *    commits the ro namespace, records the state, stops the running program
 *    and starts it again when enabled; at boot the saved state is enforced
 *    after a delay (kill when disabled after 5 s, start when enabled after
 *    8 s if not running yet). Only iccid_check is managed. */

#define REMO_DM_MSG_KEY_OLD 5468
#define REMO_DM_MSG_KEY_NEW 5469
#define REMO_FOTA_MSG_KEY 5463
#define REMO_MQTT_STATE_PATH "/etc_rw/z39_mqtt.conf"

static const char *const REMO_HOST_BIN_PATHS[] = {
    "/sbin/zte_ufi", "/sbin/zte_mifi", "/sbin/zte_cpe", "/sbin/zte_dm",
    "/bin/zte_ufi", "/bin/zte_mifi", "/bin/zte_cpe", "/bin/zte_dm",
    0
};

static const char *const REMO_EXT_PATHS[] = {
    "/mnt/userdata/bin/remo_dm_main", "/mnt/userdata/bin/zte_dm", 0
};

static const char *const REMO_HOST_PROCS[] = { "zte_ufi", "zte_mifi", "zte_cpe", "zte_dm", 0 };
static const char *const REMO_EXT_PROCS[] = { "remo_dm_main", 0 };

/* MQTT client candidates, checked in order; entries ending in .so are only
 * feature markers (not startable). */
static const char *const REMOTE_MQTT_PATHS[] = {
    "/bin/remo_mqtt_dev", "/mnt/userdata/bin/remo_mqtt_dev",
    "/sbin/remo_mqtt_dev", "/usr/bin/remo_mqtt_dev",
    "/bin/remo_mqtt", "/mnt/userdata/bin/remo_mqtt", "/sbin/remo_mqtt",
    "/mnt/userdata/bin/xinxun_mqtt_gxyd", "/bin/xinxun_mqtt_gxyd",
    "/mnt/userdata/bin/xinxun_mqtt_dev_JD", "/bin/xinxun_mqtt_dev_JD",
    "/mnt/userdata/bin/xinxun_mqtt_dev_onenet", "/bin/xinxun_mqtt_dev_onenet",
    "/mnt/userdata/bin/xinxun_mqtt_dev_zk", "/bin/xinxun_mqtt_dev_zk",
    "/mnt/userdata/bin/xinxun_mqtt_dev_zk021", "/bin/xinxun_mqtt_dev_zk021",
    "/mnt/userdata/bin/ght_mqtt_dev_xxzl", "/bin/ght_mqtt_dev_xxzl",
    "/bin/ctiot_mqtt_client", "/sbin/ctiot_mqtt_client", "/mnt/userdata/bin/ctiot_mqtt_client",
    "/lib/libmqtt_client.so", "/usr/lib/libmqtt_client.so",
    0
};
static const char *const REMOTE_MQTT_PROCS[] = {
    "remo_mqtt_dev", "remo_mqtt", "xinxun_mqtt_gxyd", "xinxun_mqtt_dev_JD",
    "xinxun_mqtt_dev_onenet", "xinxun_mqtt_dev_zk", "xinxun_mqtt_dev_zk021",
    "ght_mqtt_dev_xxzl", "ctiot_mqtt_client", 0
};

/* Secondary-authentication client candidates (checked in order). */
static const char *const REMOTE_AUTH_PATHS[] = {
    "/bin/xinxun_auth", "/mnt/userdata/bin/xinxun_auth",
    "/sbin/xinxun_auth", "/usr/bin/xinxun_auth",
    "/bin/xinxun_auth_zk", "/mnt/userdata/bin/xinxun_auth_zk",
    "/sbin/xinxun_auth_zk", "/usr/bin/xinxun_auth_zk",
    0
};

/* REMO FOTA service candidates (middle: remo_fota_se, late: renamed to
 * guanghetong_ftse in /etc/rc; also accept ght_* variants). */
static const char *const REMOTE_FOTA_PATHS[] = {
    "/bin/guanghetong_ftse", "/mnt/userdata/bin/guanghetong_ftse",
    "/sbin/guanghetong_ftse", "/usr/bin/guanghetong_ftse",
    "/bin/remo_fota_se", "/mnt/userdata/bin/remo_fota_se",
    "/sbin/remo_fota_se", "/usr/bin/remo_fota_se",
    "/bin/ght_ftse", "/mnt/userdata/bin/ght_ftse",
    "/bin/guanghetong_fota_se", "/mnt/userdata/bin/guanghetong_fota_se",
    "/bin/ght_fota_se", "/mnt/userdata/bin/ght_fota_se",
    0
};
static const char *const REMOTE_FOTA_PROCS[] = {
    "guanghetong_ftse", "remo_fota_se", "ght_ftse", "guanghetong_fota_se",
    "ght_fota_se", 0
};

static int remote_mqtt_kill_all(void);
static int remote_daemon_start(const char *path);
static int remote_qrzl_kill_all(void);
static int remote_alk_kill_all(void);

/* host binary markers, scanned in a single pass */
#define REMO_SCAN_N 6
static const char *const REMO_SCAN_NEEDLES[REMO_SCAN_N] = {
    "guanghetong_ftse",             /* 0: late family (REMO-C) */
    "xinxun%sxinxun%sxinxun%s566",  /* 1: zte_wifi_pwd validation (late C1) */
    "dm switch is off",             /* 2: remo_dm_switch is checked (REMO-B) */
    "remo_dm_switch",               /* 3: switch referenced by the host */
    "[REMO_dm]",                    /* 4: legacy built-in DM log (REMO-A/B) */
    "remo_dm_main_main"             /* 5: built-in DM engine */
};

struct remo_fw {
    int ready;
    int host_found;
    int late;
    int pwd_check;
    int switch_checked;
    int switch_ref;
    int has_engine;
    int legacy_log;
    int rc_ext;         /* /etc/rc references external remo_dm_main */
    int mqtt_found;     /* MQTT client or library present */
    int mqtt_client;    /* 1-based index into REMOTE_MQTT_PATHS, 0 none */
    int auth_found;     /* secondary-auth client present */
    int auth_client;    /* 1-based index into REMOTE_AUTH_PATHS, 0 none */
    int fota_found;     /* FOTA service present */
    int fota_client;    /* 1-based index into REMOTE_FOTA_PATHS, 0 none */
};
static struct remo_fw g_fw;

static int remote_file_exists(const char *path) {
    int fd = (int)sc6(SYS_open, (long)path, 0, 0, 0, 0, 0);
    if (fd < 0) return 0;
    sys_close(fd);
    return 1;
}

static int remote_file_contains(const char *path, const char *needle) {
    static char buf[4096 + 64];
    int fd, nlen = (int)slen(needle), keep = 0;
    if (nlen <= 0 || nlen > 63) return 0;
    fd = sys_open(path, 0);
    if (fd < 0) return 0;
    for (;;) {
        long n = sys_read(fd, buf + keep, 4096);
        int total, i;
        if (n <= 0) break;
        total = keep + (int)n;
        for (i = 0; i + nlen <= total; i++) {
            if (memcmp(buf + i, needle, (unsigned)nlen) == 0) {
                sys_close(fd);
                return 1;
            }
        }
        keep = nlen - 1;
        if (keep > total) keep = total;
        if (keep > 0) memcpy(buf, buf + total - keep, (unsigned)keep);
    }
    sys_close(fd);
    return 0;
}

/* Scan one host binary for all generation markers in a single read pass. */
static int remote_scan_host(const char *path, int hits[REMO_SCAN_N]) {
    static char buf[4096 + 64];
    int fd, lens[REMO_SCAN_N], maxlen = 0, i, done = 0, keep = 0;
    for (i = 0; i < REMO_SCAN_N; i++) {
        hits[i] = 0;
        lens[i] = (int)slen(REMO_SCAN_NEEDLES[i]);
        if (lens[i] > maxlen) maxlen = lens[i];
    }
    fd = sys_open(path, 0);
    if (fd < 0) return -1;
    for (;;) {
        long n = sys_read(fd, buf + keep, 4096);
        int total, j;
        if (n <= 0) break;
        total = keep + (int)n;
        for (i = 0; i < REMO_SCAN_N; i++) {
            if (hits[i] || lens[i] > total) continue;
            for (j = 0; j + lens[i] <= total; j++) {
                if (memcmp(buf + j, REMO_SCAN_NEEDLES[i], (unsigned)lens[i]) == 0) {
                    hits[i] = 1;
                    done++;
                    break;
                }
            }
        }
        if (done == REMO_SCAN_N) break;
        keep = maxlen - 1;
        if (keep > total) keep = total;
        if (keep > 0) memcpy(buf, buf + total - keep, (unsigned)keep);
    }
    sys_close(fd);
    return 0;
}

static void remote_fw_load(void) {
    int i, hits[REMO_SCAN_N];
    if (g_fw.ready) return;
    memset(&g_fw, 0, (unsigned)sizeof(g_fw));
    g_fw.ready = 1;
    for (i = 0; REMO_HOST_BIN_PATHS[i]; i++) {
        if (remote_file_exists(REMO_HOST_BIN_PATHS[i])) {
            g_fw.host_found = 1;
            if (remote_scan_host(REMO_HOST_BIN_PATHS[i], hits) == 0) {
                g_fw.late = hits[0];
                g_fw.pwd_check = hits[1];
                g_fw.switch_checked = hits[2];
                g_fw.switch_ref = hits[3];
                g_fw.legacy_log = hits[4];
                g_fw.has_engine = hits[5];
            }
            break;
        }
    }
    if (!g_fw.host_found) {
        if (remote_file_exists("/bin/guanghetong_ftse")) g_fw.late = 1;
        else if (remote_file_exists("/bin/remo_fota_se")) g_fw.switch_ref = 1;
    }
    if (!g_fw.late && remote_file_contains("/etc/rc", "guanghetong_ftse")) g_fw.late = 1;
    if (remote_file_contains("/etc/rc", "remo_dm_main")) g_fw.rc_ext = 1;
    for (i = 0; REMOTE_MQTT_PATHS[i]; i++) {
        const char *mp = REMOTE_MQTT_PATHS[i];
        int mlp = (int)slen(mp), is_lib;
        if (!remote_file_exists(mp)) continue;
        g_fw.mqtt_found = 1;
        is_lib = (mlp > 3 && mp[mlp - 3] == '.' && mp[mlp - 2] == 's' && mp[mlp - 1] == 'o');
        if (!is_lib && !g_fw.mqtt_client) g_fw.mqtt_client = i + 1;
    }
    for (i = 0; REMOTE_AUTH_PATHS[i]; i++) {
        if (!remote_file_exists(REMOTE_AUTH_PATHS[i])) continue;
        g_fw.auth_found = 1;
        if (!g_fw.auth_client) g_fw.auth_client = i + 1;
    }
    for (i = 0; REMOTE_FOTA_PATHS[i]; i++) {
        if (!remote_file_exists(REMOTE_FOTA_PATHS[i])) continue;
        g_fw.fota_found = 1;
        if (!g_fw.fota_client) g_fw.fota_client = i + 1;
    }
}

static int remote_gen_detect(void) {
    remote_fw_load();
    if (g_fw.late) return REMOTE_REMO_GEN_C;
    if (g_fw.switch_checked) return REMOTE_REMO_GEN_B;
    if (g_fw.switch_ref) return g_fw.has_engine ? REMOTE_REMO_GEN_B : REMOTE_REMO_GEN_C;
    if (g_fw.legacy_log) return REMOTE_REMO_GEN_A;
    if (g_fw.host_found) {
        if (remote_file_exists("/bin/guanghetong_ftse")) return REMOTE_REMO_GEN_C;
        if (remote_file_exists("/bin/remo_fota_se")) return REMOTE_REMO_GEN_B;
        return REMOTE_REMO_GEN_A;
    }
    return REMOTE_REMO_GEN_A;
}

int remote_remo_gen(void) {
    const char *p = optimize_active();
    if (seq(p, "remo-a") == 0) return REMOTE_REMO_GEN_A;
    if (seq(p, "remo-b") == 0) return REMOTE_REMO_GEN_B;
    if (seq(p, "remo-c") == 0) return REMOTE_REMO_GEN_C;
    return remote_gen_detect();
}

const char *remote_remo_gen_name(void) {
    int g = remote_remo_gen();
    if (g == REMOTE_REMO_GEN_B) return "b";
    if (g == REMOTE_REMO_GEN_C) return "c";
    return "a";
}

/* --- minimal MD5 (RFC 1321) for the late-firmware zte_wifi_pwd token --- */
static const u32 md5_k[64] = {
    0xd76aa478u, 0xe8c7b756u, 0x242070dbu, 0xc1bdceeeu, 0xf57c0fafu, 0x4787c62au, 0xa8304613u, 0xfd469501u,
    0x698098d8u, 0x8b44f7afu, 0xffff5bb1u, 0x895cd7beu, 0x6b901122u, 0xfd987193u, 0xa679438eu, 0x49b40821u,
    0xf61e2562u, 0xc040b340u, 0x265e5a51u, 0xe9b6c7aau, 0xd62f105du, 0x02441453u, 0xd8a1e681u, 0xe7d3fbc8u,
    0x21e1cde6u, 0xc33707d6u, 0xf4d50d87u, 0x455a14edu, 0xa9e3e905u, 0xfcefa3f8u, 0x676f02d9u, 0x8d2a4c8au,
    0xfffa3942u, 0x8771f681u, 0x6d9d6122u, 0xfde5380cu, 0xa4beea44u, 0x4bdecfa9u, 0xf6bb4b60u, 0xbebfbc70u,
    0x289b7ec6u, 0xeaa127fau, 0xd4ef3085u, 0x04881d05u, 0xd9d4d039u, 0xe6db99e5u, 0x1fa27cf8u, 0xc4ac5665u,
    0xf4292244u, 0x432aff97u, 0xab9423a7u, 0xfc93a039u, 0x655b59c3u, 0x8f0ccc92u, 0xffeff47du, 0x85845dd1u,
    0x6fa87e4fu, 0xfe2ce6e0u, 0xa3014314u, 0x4e0811a1u, 0xf7537e82u, 0xbd3af235u, 0x2ad7d2bbu, 0xeb86d391u
};
static const u8 md5_shift[64] = {
    7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
    5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
    4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
    6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21
};

static u32 md5_rotl(u32 x, int c) {
    return (x << c) | (x >> (32 - c));
}

static void md5_block(u32 st[4], const u8 *p) {
    u32 m[16], a = st[0], b = st[1], c = st[2], d = st[3], f, x;
    int i, g;
    for (i = 0; i < 16; i++) {
        m[i] = (u32)p[i * 4] | ((u32)p[i * 4 + 1] << 8) |
               ((u32)p[i * 4 + 2] << 16) | ((u32)p[i * 4 + 3] << 24);
    }
    for (i = 0; i < 64; i++) {
        if (i < 16) { f = (b & c) | (~b & d); g = i; }
        else if (i < 32) { f = (d & b) | (~d & c); g = (5 * i + 1) & 15; }
        else if (i < 48) { f = b ^ c ^ d; g = (3 * i + 5) & 15; }
        else { f = c ^ (b | ~d); g = (7 * i) & 15; }
        x = a + f + md5_k[i] + m[g];
        {
            u32 oldd = d, oldc = c, oldb = b;
            d = oldc;
            c = oldb;
            b = oldb + md5_rotl(x, md5_shift[i]);
            a = oldd;
        }
    }
    st[0] += a; st[1] += b; st[2] += c; st[3] += d;
}

static void md5_hex_upper(const char *str, char out[33]) {
    static const char hexd[] = "0123456789ABCDEF";
    u32 st[4];
    const u8 *msg = (const u8 *)str;
    u32 len = (u32)slen(str), i = 0, rem, bits;
    u8 block[64], digest[16];
    int j;
    st[0] = 0x67452301u; st[1] = 0xefcdab89u; st[2] = 0x98badcfeu; st[3] = 0x10325476u;
    while (len - i >= 64) { md5_block(st, msg + i); i += 64; }
    rem = len - i;
    memset(block, 0, (unsigned)sizeof(block));
    for (j = 0; j < (int)rem; j++) block[j] = msg[i + j];
    block[rem] = 0x80;
    if (rem >= 56) {
        md5_block(st, block);
        memset(block, 0, (unsigned)sizeof(block));
    }
    bits = len * 8;
    block[56] = (u8)bits;
    block[57] = (u8)(bits >> 8);
    block[58] = (u8)(bits >> 16);
    block[59] = (u8)(bits >> 24);
    md5_block(st, block);
    for (j = 0; j < 4; j++) {
        digest[j * 4] = (u8)st[j];
        digest[j * 4 + 1] = (u8)(st[j] >> 8);
        digest[j * 4 + 2] = (u8)(st[j] >> 16);
        digest[j * 4 + 3] = (u8)(st[j] >> 24);
    }
    for (j = 0; j < 16; j++) {
        out[j * 2] = hexd[digest[j] >> 4];
        out[j * 2 + 1] = hexd[digest[j] & 15];
    }
    out[32] = 0;
}

static void remote_dm_token(const char *host, const char *path, const char *port, char out[33]) {
    char buf[384], *p = buf;
    p = append(p, "xinxun");
    p = append(p, host);
    p = append(p, "xinxun");
    p = append(p, path);
    p = append(p, "xinxun");
    p = append(p, port);
    p = append(p, "566");
    *p = 0;
    md5_hex_upper(buf, out);
}

/* Backend selection follows the explicit -o profile; no profile means the
 * remote control feature (endpoints and pages) is disabled. */
int remote_mode(void) {
    const char *p = optimize_active();
    if (seq(p, "remo") == 0 || seq(p, "remo-a") == 0 || seq(p, "remo-b") == 0 || seq(p, "remo-c") == 0) {
        return REMOTE_MODE_REMO;
    }
    if (seq(p, "szxf") == 0) return REMOTE_MODE_SZXF;
    if (seq(p, "qrzl") == 0) return REMOTE_MODE_QRZL;
    if (seq(p, "alk") == 0) return REMOTE_MODE_ALK;
    return REMOTE_MODE_NONE;
}

const char *remote_mode_name(void) {
    int m = remote_mode();
    if (m == REMOTE_MODE_SZXF) return "szxf";
    if (m == REMOTE_MODE_REMO) return "remo";
    if (m == REMOTE_MODE_QRZL) return "qrzl";
    if (m == REMOTE_MODE_ALK) return "alk";
    return "";
}

int remote_available(void) {
    return remote_mode() != REMOTE_MODE_NONE;
}

/* At boot the stock /etc/rc starts /bin/terminal_mgmt directly (console output).
 * After z39webd is up, adopt it in a detached child: when remote control is
 * enabled, replace the stock-started process with the pty-supervised one so
 * the output is captured for the web UI. */
void remote_boot_adopt(void) {
    char en[8];
    long pid;
    int mode = remote_mode();
    if (mode == REMOTE_MODE_REMO) {
        /* MQTT disabled by the user: /etc/rc may still start the stock client
         * around boot, so wait a little and stop it once the system settles. */
        if (!remote_mqtt_available() || remote_mqtt_enabled()) return;
        pid = sc6(SYS_fork, 0, 0, 0, 0, 0, 0);
        if (pid != 0) return;
        if (g_listen_fd >= 0) sys_close(g_listen_fd);
        if (g_lock_fd >= 0) sys_close(g_lock_fd);
        sys_sleep_ms(6000);
        if (!remote_mqtt_enabled()) {
            remote_mqtt_kill_all();
            sys_sleep_ms(2000);
            if (!remote_mqtt_enabled()) remote_mqtt_kill_all();
        }
        sys_exit(0);
    }
    if (mode == REMOTE_MODE_QRZL) {
        /* Only act when the user saved the QRZL page before (state file set):
         * enabled=0 kills the stock-started qrzl_app/qrzl_vsim after boot;
         * enabled=1 starts it when the firmware does not (e.g. MZ805). */
        int est = remote_qrzl_enabled_state();
        if (est < 0) return;
        pid = sc6(SYS_fork, 0, 0, 0, 0, 0, 0);
        if (pid != 0) return;
        if (g_listen_fd >= 0) sys_close(g_listen_fd);
        if (g_lock_fd >= 0) sys_close(g_lock_fd);
        /* wait 15 s before killing a stock-started program when disabled:
         * killing it earlier right after boot makes MZ805 reboot repeatedly */
        sys_sleep_ms(est == 0 ? 15000 : 8000);
        if (est == 0) {
            if (remote_qrzl_enabled_state() == 0) {
                remote_qrzl_kill_all();
                sys_sleep_ms(2000);
                if (remote_qrzl_enabled_state() == 0) remote_qrzl_kill_all();
            }
        } else if (remote_qrzl_enabled_state() == 1 && !remote_qrzl_running(0, 0, 0)) {
            const char *prog = remote_qrzl_prog_path();
            if (prog[0]) remote_daemon_start(prog);
        }
        sys_exit(0);
    }
    if (mode == REMOTE_MODE_ALK) {
        /* Only act when the user saved the ALK page before (state file set):
         * enabled=0 kills the stock-started iccid_check after boot;
         * enabled=1 starts it when the firmware does not (most do). */
        int est = remote_alk_enabled_state();
        if (est < 0) return;
        pid = sc6(SYS_fork, 0, 0, 0, 0, 0, 0);
        if (pid != 0) return;
        if (g_listen_fd >= 0) sys_close(g_listen_fd);
        if (g_lock_fd >= 0) sys_close(g_lock_fd);
        sys_sleep_ms(est == 0 ? 5000 : 8000);
        if (est == 0) {
            if (remote_alk_enabled_state() == 0) {
                remote_alk_kill_all();
                sys_sleep_ms(1500);
                if (remote_alk_enabled_state() == 0) remote_alk_kill_all();
            }
        } else if (remote_alk_enabled_state() == 1 && !remote_alk_running(0, 0, 0)) {
            const char *prog = remote_alk_prog_path();
            if (prog[0]) remote_daemon_start(prog);
        }
        sys_exit(0);
    }
    if (mode != REMOTE_MODE_SZXF) return;
    en[0] = 0;
    nv_get("terminal_mgmt_enable", en, (int)sizeof(en));
    if (seq(en, "1") != 0) return;
    pid = sc6(SYS_fork, 0, 0, 0, 0, 0, 0);
    if (pid != 0) return;
    if (g_listen_fd >= 0) sys_close(g_listen_fd);
    if (g_lock_fd >= 0) sys_close(g_lock_fd);
    sys_sleep_ms(3000);
    en[0] = 0;
    nv_get("terminal_mgmt_enable", en, (int)sizeof(en));
    if (seq(en, "1") != 0) sys_exit(0);
    {
        char psline[256];
        int tpid = 0, tries;
        for (tries = 0; tries < 15; tries++) {
            if (remote_probe(psline, (int)sizeof(psline), &tpid) && tpid > 0) break;
            sys_sleep_ms(200);
        }
        if (tpid > 0) {
            tm_stop(psline, (int)sizeof(psline), &tpid);
        }
        if (tm_start() == 0) logmsg("[z39webd] remote tm adopted at boot\n");
    }
    sys_exit(0);
}

static int remote_nv_set(const char *key, const char *val) {
    char arg[320], out[64], *p = arg;
    char *argv[4];
    p = append(p, key);
    if (p - arg < (int)sizeof(arg) - 2) *p++ = '=';
    while (*val && p - arg < (int)sizeof(arg) - 1) *p++ = *val++;
    *p = 0;
    argv[0] = "/bin/nv";
    argv[1] = "set";
    argv[2] = arg;
    argv[3] = 0;
    if (run_capture(argv, out, (int)sizeof(out)) < 0) return -1;
    return 0;
}

static int remote_nv_save(void) {
    char *argv[3];
    char out[64];
    argv[0] = "/bin/nv";
    argv[1] = "save";
    argv[2] = 0;
    if (run_capture(argv, out, (int)sizeof(out)) < 0) return -1;
    return 0;
}

static void remote_mirror_func_nv(const char *key, const char *val) {
    char path[160], *p = path;
    p = append(p, "/etc_rw/func_nv/");
    p = append(p, key);
    *p = 0;
    write_file_all(path, val, (int)slen(val));
}

static int remote_ext_dm_exists(void) {
    int i;
    for (i = 0; REMO_EXT_PATHS[i]; i++) {
        if (remote_file_exists(REMO_EXT_PATHS[i])) return 1;
    }
    return 0;
}

int remote_set_all(const char *enabled, const char *name, const char *uri, const char *port) {
    int fails = 0;
    if (remote_nv_set("terminal_mgmt_enable", enabled) != 0) fails++;
    if (remote_nv_set("TM_SERVER_NAME", name) != 0) fails++;
    if (remote_nv_set("URI_FIELD", uri) != 0) fails++;
    if (remote_nv_set("TM_SERVER_PORT", port) != 0) fails++;
    return fails == 0 ? 0 : -1;
}

int remote_remo_set(const char *enabled, const char *name, const char *uri, const char *port) {
    int fails = 0, gen = remote_remo_gen(), on;
    const char *onoff = seq(enabled, "1") == 0 ? "1" : "0";
    on = seq(enabled, "1") == 0;
    remote_fw_load();
    if (gen == REMOTE_REMO_GEN_A) {
        /* early: DM starts unless remo_dm_main_enable == "1" */
        if (remote_nv_set("remo_dm_switch", onoff) != 0) fails++;
        if (remote_nv_set("remo_dm_main_enable", on ? "0" : "1") != 0) fails++;
    } else if (gen == REMOTE_REMO_GEN_B) {
        /* middle: built-in DM gated by main_enable != "1" and switch != "0" */
        if (remote_nv_set("remo_dm_switch", onoff) != 0) fails++;
        if (remote_nv_set("remo_dm_main_enable", "0") != 0) fails++;
    } else {
        /* late: built-in DM ignores remo_dm_switch; remo_dm_disable=1 blocks
         * reporting, zte_wifi_pwd must match MD5(host/path/port) or the
         * firmware falls back to its built-in server. When /etc/rc has no
         * external remo_dm_main block, main_enable == "1" simply skips the
         * built-in DM thread (no message queue is created at next boot), so
         * use it to stop the thread; when /etc/rc launches an external app,
         * main_enable == "1" without that app would reset NV and reboot, so
         * keep it 0 and rely on remo_dm_disable=1. */
        if (g_fw.has_engine && !g_fw.rc_ext) {
            if (remote_nv_set("remo_dm_main_enable", on ? "0" : "1") != 0) fails++;
        } else {
            int ext_on = on && g_fw.rc_ext && remote_ext_dm_exists();
            if (remote_nv_set("remo_dm_main_enable", ext_on ? "1" : "0") != 0) fails++;
        }
        if (remote_nv_set("remo_dm_switch", onoff) != 0) fails++;
        if (remote_nv_set("remo_dm_disable", on ? "0" : "1") != 0) fails++;
    }
    if (remote_nv_set("remo_dm_request_host", name) != 0) fails++;
    if (remote_nv_set("remo_dm_request_path", uri) != 0) fails++;
    if (remote_nv_set("remo_dm_request_port", port) != 0) fails++;
    if (gen == REMOTE_REMO_GEN_C) {
        if (name[0] && uri[0] && port[0]) {
            char tok[33];
            remote_dm_token(name, uri, port, tok);
            if (remote_nv_set("zte_wifi_pwd", tok) != 0) fails++;
        }
        remote_mirror_func_nv("remo_dm_switch", onoff);
        remote_mirror_func_nv("remo_dm_request_host", name);
        remote_mirror_func_nv("remo_dm_request_path", uri);
        remote_mirror_func_nv("remo_dm_request_port", port);
    }
    if (remote_nv_save() != 0) fails++;
    return fails == 0 ? 0 : -1;
}

int remote_remo_available(void) {
    int i;
    remote_fw_load();
    /* late variant without a built-in DM engine (e.g. MZ32W mqtt) can only
     * run DM through the external remo_dm_main binary */
    if (g_fw.late && !g_fw.has_engine) return remote_ext_dm_exists();
    for (i = 0; REMO_HOST_BIN_PATHS[i]; i++) {
        if (remote_file_exists(REMO_HOST_BIN_PATHS[i])) return 1;
    }
    return remote_ext_dm_exists();
}

int remote_remo_enabled(void) {
    char m[16], s[16], dis[8];
    int gen = remote_remo_gen();
    m[0] = s[0] = dis[0] = 0;
    nv_get("remo_dm_main_enable", m, (int)sizeof(m));
    nv_get("remo_dm_switch", s, (int)sizeof(s));
    nv_get("remo_dm_disable", dis, (int)sizeof(dis));
    if (gen == REMOTE_REMO_GEN_A) {
        if (m[0]) return seq(m, "1") != 0;
        if (s[0]) return seq(s, "1") == 0;
        return 0;
    }
    if (gen == REMOTE_REMO_GEN_B) {
        if (seq(m, "1") == 0) return remote_ext_dm_exists();
        if (s[0] && seq(s, "0") == 0) return 0;
        return 1;
    }
    remote_fw_load();
    /* late: main_enable == "1" skips the built-in engine; it enables the
     * external remo_dm_main only when /etc/rc actually launches it. Otherwise
     * the built-in engine gate is remo_dm_disable != "1" (remo_dm_switch is
     * ignored by the engine). */
    if (seq(m, "1") == 0) return g_fw.rc_ext && remote_ext_dm_exists();
    if (g_fw.has_engine) return seq(dis, "1") != 0;
    /* late variant without built-in DM (external remo_dm_main only) */
    if (seq(dis, "1") == 0) return 0;
    if (s[0]) return seq(s, "1") == 0;
    return 0;
}

/* The built-in DM threads create a SysV message queue before waiting for the
 * network: key 5468 on early firmware, 5469 on middle/late firmware. */
static int remote_msg_queue_active(int key) {
    static char buf[8192];
    char *p = buf;
    int n = read_file_all("/proc/sysvipc/msg", buf, (int)sizeof(buf));
    if (n <= 0) return 0;
    while (*p) {
        char *eol = p;
        long k = 0;
        int any = 0;
        while (*eol && *eol != '\n') eol++;
        while (*p == ' ' || *p == '\t') p++;
        while (is_digit(*p)) { k = k * 10 + (*p - '0'); p++; any = 1; }
        if (any && k == (long)key && (*p == ' ' || *p == '\t')) return 1;
        p = *eol ? eol + 1 : eol;
    }
    return 0;
}

static int remote_probe_proc(const char *name, char *psline, int psz, int *pid) {
    char *argv[4];
    char cmd[128];
    char out[512];
    char *cp = cmd;
    int i, n = 0;
    *pid = 0;
    if (psz > 0) psline[0] = 0;
    cp = append(cp, "ps 2>/dev/null | grep ");
    cp = append(cp, name);
    cp = append(cp, " | grep -v grep");
    *cp = 0;
    argv[0] = "/bin/sh";
    argv[1] = "-c";
    argv[2] = cmd;
    argv[3] = 0;
    out[0] = 0;
    run_capture(argv, out, (int)sizeof(out));
    for (i = 0; out[i] && out[i] != '\r' && out[i] != '\n'; i++) {
        if (n < psz - 1) psline[n++] = out[i];
    }
    if (psz > 0) psline[n] = 0;
    if (n == 0) return 0;
    {
        int v = 0, any = 0;
        i = 0;
        while (psline[i] == ' ' || psline[i] == '\t') i++;
        while (is_digit(psline[i])) { v = v * 10 + (psline[i] - '0'); i++; any = 1; }
        if (any) *pid = v;
    }
    return 1;
}

static int remote_probe_any(const char *const *names, char *psline, int psz, int *pid) {
    int i, p = 0;
    for (i = 0; names[i]; i++) {
        if (remote_probe_proc(names[i], psline, psz, &p)) {
            if (pid) *pid = p;
            return 1;
        }
    }
    return 0;
}

/* returns 1 when a terminal_mgmt process is found, fills the first ps line and its pid */
int remote_probe(char *psline, int psz, int *pid) {
    return remote_probe_proc("terminal_mgmt", psline, psz, pid);
}

static void remote_fill_proc(const char *line, int p, int *pid, char *psline, int psz) {
    int i;
    if (pid) *pid = p;
    if (psz > 0 && psline) {
        for (i = 0; i < psz - 1 && line[i]; i++) psline[i] = line[i];
        psline[i] = 0;
    }
}

/* REMO running-state probe:
 *  - external remo_dm_main process alive -> running (all generations);
 *  - otherwise the generation-specific DM message queue (5468 early /
 *    5469 middle+late) must exist in /proc/sysvipc/msg; the host process is
 *    only used to fill pid/ps (a live zte_ufi/zte_mifi process alone does not
 *    mean DM is running). The host binary must contain a built-in DM engine. */
int remote_remo_dm_running(int *pid, char *psline, int psz) {
    char line[256];
    int p = 0, gen, key;
    if (pid) *pid = 0;
    if (psz > 0 && psline) psline[0] = 0;
    if (remote_probe_any(REMO_EXT_PROCS, line, (int)sizeof(line), &p)) {
        remote_fill_proc(line, p, pid, psline, psz);
        return 1;
    }
    remote_fw_load();
    if (!g_fw.has_engine) return 0;
    gen = remote_remo_gen();
    key = (gen == REMOTE_REMO_GEN_A) ? REMO_DM_MSG_KEY_OLD : REMO_DM_MSG_KEY_NEW;
    if (!remote_msg_queue_active(key)) return 0;
    if (remote_probe_any(REMO_HOST_PROCS, line, (int)sizeof(line), &p)) {
        remote_fill_proc(line, p, pid, psline, psz);
    }
    return 1;
}

/* Build the runtime log shown under the remote status from /proc: the DM
 * process snapshot (cmdline, status, wchan, task thread comm list) plus the
 * relevant /proc/sysvipc/msg queue line (key 5468 early / 5469 middle+late). */
int remote_remo_proc_log(char *out, int maxn) {
    char cmd[900], *cp = cmd, psline[256];
    int pid = 0, gen, key;
    char *argv[4];
    if (maxn <= 1) return -1;
    out[0] = 0;
    remote_fw_load();
    gen = remote_remo_gen();
    key = (gen == REMOTE_REMO_GEN_A) ? REMO_DM_MSG_KEY_OLD : REMO_DM_MSG_KEY_NEW;
    if (!remote_probe_any(REMO_EXT_PROCS, psline, (int)sizeof(psline), &pid)) {
        remote_probe_any(REMO_HOST_PROCS, psline, (int)sizeof(psline), &pid);
    }
    cp = append(cp, "echo '");
    cp = append(cp, "[remo] gen=");
    cp = append(cp, remote_remo_gen_name());
    cp = append(cp, " queue_key=");
    cp = append_int(cp, key);
    cp = append(cp, " queue=");
    cp = append(cp, remote_msg_queue_active(key) ? "present" : "absent");
    cp = append(cp, " pid=");
    cp = append_int(cp, pid);
    cp = append(cp, "'\n");
    if (pid > 0) {
        cp = append(cp, "echo '== /proc/"); cp = append_int(cp, pid); cp = append(cp, "/cmdline =='\n");
        cp = append(cp, "tr '\\0' ' ' < /proc/"); cp = append_int(cp, pid); cp = append(cp, "/cmdline 2>/dev/null; echo\n");
        cp = append(cp, "echo '== /proc/"); cp = append_int(cp, pid); cp = append(cp, "/status =='\n");
        cp = append(cp, "grep -E '^(Name|State|Tgid|Pid|PPid|Threads|VmRSS|VmSize):' /proc/"); cp = append_int(cp, pid); cp = append(cp, "/status 2>/dev/null\n");
        cp = append(cp, "echo '== /proc/"); cp = append_int(cp, pid); cp = append(cp, "/wchan =='\n");
        cp = append(cp, "cat /proc/"); cp = append_int(cp, pid); cp = append(cp, "/wchan 2>/dev/null; echo\n");
        cp = append(cp, "echo '== threads (task/*/comm) =='\n");
        cp = append(cp, "for t in /proc/"); cp = append_int(cp, pid); cp = append(cp, "/task/*; do printf '%s ' ${t##*/}; cat $t/comm 2>/dev/null; done\n");
    } else {
        cp = append(cp, "echo '== process =='\necho '(not running)'\n");
    }
    cp = append(cp, "echo '== /proc/sysvipc/msg (key ");
    cp = append_int(cp, key);
    cp = append(cp, ") =='\n");
    cp = append(cp, "head -1 /proc/sysvipc/msg 2>/dev/null\n");
    cp = append(cp, "grep '^ *");
    cp = append_int(cp, key);
    cp = append(cp, " ' /proc/sysvipc/msg 2>/dev/null\n");
    *cp = 0;
    argv[0] = "/bin/sh";
    argv[1] = "-c";
    argv[2] = cmd;
    argv[3] = 0;
    run_capture(argv, out, maxn);
    return 0;
}

/* --- REMO MQTT client configuration and runtime inspection --- */

int remote_mqtt_available(void) {
    remote_fw_load();
    return g_fw.mqtt_found;
}

const char *remote_mqtt_client_path(void) {
    char en[8];
    remote_fw_load();
    en[0] = 0;
    nv_get("remo_mqtt_dev_enable", en, (int)sizeof(en));
    if (seq(en, "1") == 0 && remote_file_exists("/mnt/userdata/bin/remo_mqtt_dev")) {
        return "/mnt/userdata/bin/remo_mqtt_dev";
    }
    if (g_fw.mqtt_client > 0) return REMOTE_MQTT_PATHS[g_fw.mqtt_client - 1];
    return "";
}

/* z39webd-managed switch (stock rc has no usable off value for the client). */
int remote_mqtt_enabled(void) {
    if (remote_file_contains(REMO_MQTT_STATE_PATH, "enabled=0")) return 0;
    return 1;
}

static int remote_ps_kill_grep(const char *pattern, int sig) {
    char cmd[200], *cp = cmd;
    char out[2048];
    char *argv[4];
    char *p;
    int n = 0;
    cp = append(cp, "ps 2>/dev/null | grep -E '");
    cp = append(cp, pattern);
    cp = append(cp, "' | grep -v grep");
    *cp = 0;
    out[0] = 0;
    argv[0] = "/bin/sh";
    argv[1] = "-c";
    argv[2] = cmd;
    argv[3] = 0;
    run_capture(argv, out, (int)sizeof(out));
    p = out;
    while (*p) {
        char *eol = p;
        int pid = 0, any = 0;
        while (*eol && *eol != '\n' && *eol != '\r') eol++;
        while (*p == ' ' || *p == '\t') p++;
        while (is_digit(*p)) { pid = pid * 10 + (*p - '0'); p++; any = 1; }
        if (any && pid > 0) { sys_kill(pid, sig); n++; }
        while (*eol == '\r' || *eol == '\n') eol++;
        p = eol;
    }
    return n;
}

static int remote_mqtt_kill_all(void) {
    int n = remote_ps_kill_grep("remo_mqtt|xinxun_mqtt|ght_mqtt|ctiot_mqtt", 15);
    sys_sleep_ms(200);
    n += remote_ps_kill_grep("remo_mqtt|xinxun_mqtt|ght_mqtt|ctiot_mqtt", 9);
    return n;
}

static int remote_daemon_start(const char *path) {
    char cmd[300], *cp = cmd;
    char *argv[4];
    if (!path || !path[0]) return -1;
    cp = append(cp, "(sh -c 'trap \"\" HUP; ");
    cp = append(cp, path);
    cp = append(cp, " >/dev/null 2>&1 </dev/null &')");
    *cp = 0;
    argv[0] = "/bin/sh";
    argv[1] = "-c";
    argv[2] = cmd;
    argv[3] = 0;
    return run_simple(argv);
}

int remote_mqtt_set(const char *enabled, const char *host, const char *port, const char *username, const char *password, const char *report_time, const char *table_first, const char *table_loop) {
    int fails = 0, on = seq(enabled, "1") == 0;
    if (remote_nv_set("remo_mqtt_request_host", host) != 0) fails++;
    if (remote_nv_set("remo_mqtt_request_port", port) != 0) fails++;
    if (remote_nv_set("remo_mqtt_request_username", username) != 0) fails++;
    if (remote_nv_set("remo_mqtt_request_password", password) != 0) fails++;
    if (remote_nv_set("remo_mqtt_report_time", report_time) != 0) fails++;
    if (remote_nv_set("remo_mqtt_table_first", table_first) != 0) fails++;
    if (remote_nv_set("remo_mqtt_table_loop", table_loop) != 0) fails++;
    if (remote_nv_save() != 0) fails++;
    if (write_file_all(REMO_MQTT_STATE_PATH, on ? "enabled=1\n" : "enabled=0\n", 10) != 0) fails++;
    if (fails != 0) return -1;
    remote_mqtt_kill_all();
    if (on) {
        const char *p = remote_mqtt_client_path();
        if (!p[0]) return -1;
        sys_sleep_ms(50);
        if (remote_daemon_start(p) != 0) return -1;
    }
    return 0;
}

int remote_mqtt_running(int *pid, char *psline, int psz) {
    char line[256];
    int p = 0;
    if (pid) *pid = 0;
    if (psz > 0 && psline) psline[0] = 0;
    if (remote_probe_any(REMOTE_MQTT_PROCS, line, (int)sizeof(line), &p)) {
        remote_fill_proc(line, p, pid, psline, psz);
        return 1;
    }
    return 0;
}

static void remote_hex4(int v, char out[5]) {
    static const char hx[] = "0123456789ABCDEF";
    out[0] = hx[(v >> 12) & 15];
    out[1] = hx[(v >> 8) & 15];
    out[2] = hx[(v >> 4) & 15];
    out[3] = hx[v & 15];
    out[4] = 0;
}

/* Runtime log for the MQTT client from /proc: process snapshot (cmdline,
 * status, wchan if exposed, threads, fd table incl. /dev/logcat_printf and
 * sockets), TCP/TCP6 rows matching the configured port, and the log device. */
int remote_mqtt_proc_log(char *out, int maxn) {
    char cmd[1600], *cp = cmd, psline[256], port[16], hexp[8];
    int pid = 0, running, pv = 0;
    char *argv[4];
    if (maxn <= 1) return -1;
    out[0] = 0;
    running = remote_mqtt_running(&pid, psline, (int)sizeof(psline));
    port[0] = 0;
    nv_get("remo_mqtt_request_port", port, (int)sizeof(port));
    if (digits_only(port, 1, 5)) {
        long v = parse_dec(port);
        if (v >= 1 && v <= 65535) pv = (int)v;
    }
    remote_hex4(pv, hexp);
    cp = append(cp, "echo '[mqtt] client=");
    cp = append(cp, remote_mqtt_client_path());
    cp = append(cp, " enabled=");
    cp = append(cp, remote_mqtt_enabled() ? "1" : "0");
    cp = append(cp, " pid=");
    cp = append_int(cp, running ? pid : 0);
    cp = append(cp, " port=");
    cp = append_int(cp, pv);
    cp = append(cp, "'\n");
    if (running && pid > 0) {
        cp = append(cp, "echo '== /proc/"); cp = append_int(cp, pid); cp = append(cp, "/cmdline =='\n");
        cp = append(cp, "tr '\\0' ' ' < /proc/"); cp = append_int(cp, pid); cp = append(cp, "/cmdline 2>/dev/null; echo\n");
        cp = append(cp, "echo '== /proc/"); cp = append_int(cp, pid); cp = append(cp, "/status =='\n");
        cp = append(cp, "grep -E '^(Name|State|Tgid|Pid|PPid|Threads|VmRSS|VmSize):' /proc/"); cp = append_int(cp, pid); cp = append(cp, "/status 2>/dev/null\n");
        cp = append(cp, "echo '== /proc/"); cp = append_int(cp, pid); cp = append(cp, "/wchan =='\n");
        cp = append(cp, "cat /proc/"); cp = append_int(cp, pid); cp = append(cp, "/wchan 2>/dev/null; echo\n");
        cp = append(cp, "echo '== threads (task/*/comm) =='\n");
        cp = append(cp, "for t in /proc/"); cp = append_int(cp, pid); cp = append(cp, "/task/*; do printf '%s ' ${t##*/}; cat $t/comm 2>/dev/null; done\n");
        cp = append(cp, "echo '== /proc/"); cp = append_int(cp, pid); cp = append(cp, "/fd =='\n");
        cp = append(cp, "ls -l /proc/"); cp = append_int(cp, pid); cp = append(cp, "/fd 2>/dev/null | head -40\n");
    } else {
        cp = append(cp, "echo '== process =='\necho '(not running)'\n");
    }
    if (pv > 0) {
        cp = append(cp, "echo '== /proc/net/tcp (port "); cp = append_int(cp, pv); cp = append(cp, ") =='\n");
        cp = append(cp, "head -1 /proc/net/tcp 2>/dev/null\n");
        cp = append(cp, "grep -i ':"); cp = append(cp, hexp); cp = append(cp, " ' /proc/net/tcp 2>/dev/null\n");
        cp = append(cp, "echo '== /proc/net/tcp6 (port "); cp = append_int(cp, pv); cp = append(cp, ") =='\n");
        cp = append(cp, "head -1 /proc/net/tcp6 2>/dev/null\n");
        cp = append(cp, "grep -i ':"); cp = append(cp, hexp); cp = append(cp, " ' /proc/net/tcp6 2>/dev/null\n");
    }
    cp = append(cp, "echo '== /dev/logcat_printf =='\nls -l /dev/logcat_printf 2>/dev/null\n");
    *cp = 0;
    argv[0] = "/bin/sh";
    argv[1] = "-c";
    argv[2] = cmd;
    argv[3] = 0;
    run_capture(argv, out, maxn);
    return 0;
}


/* --- REMO secondary authentication (xinxun_auth) helpers --- */

int remote_auth_available(void) {
    remote_fw_load();
    return g_fw.auth_found;
}

const char *remote_auth_client_path(void) {
    char en[8];
    remote_fw_load();
    en[0] = 0;
    nv_get("xinxun_auth_enable", en, (int)sizeof(en));
    if (seq(en, "1") == 0 && remote_file_exists("/mnt/userdata/bin/xinxun_auth")) {
        return "/mnt/userdata/bin/xinxun_auth";
    }
    if (g_fw.auth_client > 0) return REMOTE_AUTH_PATHS[g_fw.auth_client - 1];
    return "";
}

/* xinxun_auth exits at startup only when xinxun_auth_switch == "0". */
int remote_auth_enabled(void) {
    char sw[8];
    sw[0] = 0;
    nv_get("xinxun_auth_switch", sw, (int)sizeof(sw));
    if (seq(sw, "0") == 0) return 0;
    return 1;
}

void remote_auth_slot(char *out, int outsz) {
    char slot[16];
    if (outsz <= 0) return;
    slot[0] = 0;
    nv_get("remo_uicc_sim", slot, (int)sizeof(slot));
    if (!slot[0] || !digits_only(slot, 1, 4)) {
        slot[0] = '1';
        slot[1] = 0;
    }
    if ((int)slen(slot) >= outsz) {
        int i;
        for (i = 0; i < outsz - 1; i++) out[i] = slot[i];
        out[i] = 0;
        return;
    }
    memcpy(out, slot, slen(slot) + 1);
}

void remote_auth_whitelist_key(char *out, int outsz) {
    char slot[16], *p = out;
    if (outsz <= 0) return;
    remote_auth_slot(slot, (int)sizeof(slot));
    p = append(p, "auth_whitelist");
    p = append(p, slot);
    *p = 0;
    if ((int)slen(out) >= outsz) out[outsz - 1] = 0;
}

int remote_auth_running(int *pid, char *psline, int psz) {
    char line[256];
    int p = 0;
    if (pid) *pid = 0;
    if (psz > 0 && psline) psline[0] = 0;
    if (remote_probe_proc("xinxun_auth", line, (int)sizeof(line), &p)) {
        remote_fill_proc(line, p, pid, psline, psz);
        return 1;
    }
    return 0;
}

static int remote_auth_kill_all(void) {
    int n = remote_ps_kill_grep("xinxun_auth", 15);
    sys_sleep_ms(200);
    n += remote_ps_kill_grep("xinxun_auth", 9);
    return n;
}

/* Remove MAC DROP rules inserted by xinxun_auth (FORWARD IPv4 and mangle
 * PREROUTING IPv6). Only rules with a mac-source match are touched. */
static void remote_auth_cleanup_rules(void) {
    char *argv[4];
    char out[64];
    argv[0] = "/bin/sh";
    argv[1] = "-c";
    argv[2] = "iptables -S FORWARD 2>/dev/null | grep 'mac-source' | grep 'DROP' | sed 's/^-A /-D /' | while read r; do iptables $r; done; "
              "ip6tables -t mangle -S PREROUTING 2>/dev/null | grep 'mac-source' | grep 'DROP' | sed 's/^-A /-D /' | while read r; do ip6tables -t mangle $r; done";
    argv[3] = 0;
    out[0] = 0;
    run_capture(argv, out, (int)sizeof(out));
}

int remote_auth_set(const char *enabled, const char *host, const char *path, const char *whitelist) {
    char wkey[48];
    int fails = 0, on = seq(enabled, "1") == 0;
    const char *client;
    remote_auth_whitelist_key(wkey, (int)sizeof(wkey));
    if (remote_nv_set("xinxun_auth_switch", on ? "1" : "0") != 0) fails++;
    if (remote_nv_set("auth_custom_host", host) != 0) fails++;
    if (remote_nv_set("auth_custom_path", path) != 0) fails++;
    if (remote_nv_set(wkey, whitelist) != 0) fails++;
    if (remote_nv_set("auth_local_switch", "0") != 0) fails++;
    if (remote_nv_save() != 0) fails++;
    if (fails != 0) return -1;
    remote_auth_kill_all();
    remote_auth_cleanup_rules();
    if (on) {
        client = remote_auth_client_path();
        if (!client[0]) return -1;
        sys_sleep_ms(50);
        if (remote_daemon_start(client) != 0) return -1;
    }
    return 0;
}

int remote_auth_proc_log(char *out, int maxn) {
    char cmd[1800], *cp = cmd, psline[256], slot[16], wkey[48], sw[8], local[8];
    int pid = 0, running;
    char *argv[4];
    if (maxn <= 1) return -1;
    out[0] = 0;
    running = remote_auth_running(&pid, psline, (int)sizeof(psline));
    remote_auth_slot(slot, (int)sizeof(slot));
    remote_auth_whitelist_key(wkey, (int)sizeof(wkey));
    sw[0] = local[0] = 0;
    nv_get("xinxun_auth_switch", sw, (int)sizeof(sw));
    nv_get("auth_local_switch", local, (int)sizeof(local));
    cp = append(cp, "echo '[auth] client=");
    cp = append(cp, remote_auth_client_path());
    cp = append(cp, " enabled=");
    cp = append(cp, remote_auth_enabled() ? "1" : "0");
    cp = append(cp, " switch=");
    cp = append(cp, sw);
    cp = append(cp, " local_switch=");
    cp = append(cp, local);
    cp = append(cp, " slot=");
    cp = append(cp, slot);
    cp = append(cp, " whitelist_key=");
    cp = append(cp, wkey);
    cp = append(cp, " pid=");
    cp = append_int(cp, running ? pid : 0);
    cp = append(cp, "'\n");
    if (running && pid > 0) {
        cp = append(cp, "echo '== /proc/"); cp = append_int(cp, pid); cp = append(cp, "/cmdline =='\n");
        cp = append(cp, "tr '\\0' ' ' < /proc/"); cp = append_int(cp, pid); cp = append(cp, "/cmdline 2>/dev/null; echo\n");
        cp = append(cp, "echo '== /proc/"); cp = append_int(cp, pid); cp = append(cp, "/status =='\n");
        cp = append(cp, "grep -E '^(Name|State|Tgid|Pid|PPid|Threads|VmRSS|VmSize):' /proc/"); cp = append_int(cp, pid); cp = append(cp, "/status 2>/dev/null\n");
        cp = append(cp, "echo '== /proc/"); cp = append_int(cp, pid); cp = append(cp, "/wchan =='\n");
        cp = append(cp, "cat /proc/"); cp = append_int(cp, pid); cp = append(cp, "/wchan 2>/dev/null; echo\n");
        cp = append(cp, "echo '== threads (task/*/comm) =='\n");
        cp = append(cp, "for t in /proc/"); cp = append_int(cp, pid); cp = append(cp, "/task/*; do printf '%s ' ${t##*/}; cat $t/comm 2>/dev/null; done\n");
        cp = append(cp, "echo '== /proc/"); cp = append_int(cp, pid); cp = append(cp, "/fd =='\n");
        cp = append(cp, "ls -l /proc/"); cp = append_int(cp, pid); cp = append(cp, "/fd 2>/dev/null | head -40\n");
    } else {
        cp = append(cp, "echo '== process =='\necho '(not running)'\n");
    }
    cp = append(cp, "echo '== auth nv =='\n");
    cp = append(cp, "printf 'auth_local_switch='; nv get auth_local_switch 2>/dev/null; echo\n");
    cp = append(cp, "printf 'auth_onlinelist='; nv get auth_onlinelist 2>/dev/null; echo\n");
    cp = append(cp, "printf 'secondary_auth_list='; nv get secondary_auth_list 2>/dev/null; echo\n");
    cp = append(cp, "printf 'auth_entry_flag='; nv get auth_entry_flag 2>/dev/null; echo\n");
    cp = append(cp, "printf 'auth_entry_result='; nv get auth_entry_result 2>/dev/null; echo\n");
    cp = append(cp, "printf 'send_code_flag='; nv get send_code_flag 2>/dev/null; echo\n");
    cp = append(cp, "printf 'send_code_result='; nv get send_code_result 2>/dev/null; echo\n");
    cp = append(cp, "printf '"); cp = append(cp, wkey); cp = append(cp, "='; nv get "); cp = append(cp, wkey); cp = append(cp, " 2>/dev/null; echo\n");
    cp = append(cp, "echo '== iptables FORWARD (mac DROP) =='\n");
    cp = append(cp, "iptables -S FORWARD 2>/dev/null | grep 'mac-source' | grep 'DROP' | head -20\n");
    cp = append(cp, "echo '== ip6tables mangle PREROUTING (mac DROP) =='\n");
    cp = append(cp, "ip6tables -t mangle -S PREROUTING 2>/dev/null | grep 'mac-source' | grep 'DROP' | head -20\n");
    *cp = 0;
    argv[0] = "/bin/sh";
    argv[1] = "-c";
    argv[2] = cmd;
    argv[3] = 0;
    run_capture(argv, out, maxn);
    return 0;
}

/* --- REMO FOTA service (remo_fota_se / guanghetong_ftse) helpers --- */

int remote_fota_available(void) {
    remote_fw_load();
    return g_fw.fota_found;
}

const char *remote_fota_client_path(void) {
    char en[8];
    int i;
    remote_fw_load();
    en[0] = 0;
    nv_get("remo_fota_se_enable", en, (int)sizeof(en));
    if (seq(en, "1") == 0) {
        for (i = 0; REMOTE_FOTA_PATHS[i]; i++) {
            if (sstarts(REMOTE_FOTA_PATHS[i], "/mnt/userdata/bin/") &&
                remote_file_exists(REMOTE_FOTA_PATHS[i])) {
                return REMOTE_FOTA_PATHS[i];
            }
        }
    }
    if (g_fw.fota_client > 0) return REMOTE_FOTA_PATHS[g_fw.fota_client - 1];
    return "";
}

int remote_fota_running(int *pid, char *psline, int psz) {
    char line[256];
    int p = 0;
    if (pid) *pid = 0;
    if (psz > 0 && psline) psline[0] = 0;
    if (remote_probe_any(REMOTE_FOTA_PROCS, line, (int)sizeof(line), &p)) {
        remote_fill_proc(line, p, pid, psline, psz);
        return 1;
    }
    return 0;
}

int remote_fota_set(const char *host, const char *port, const char *update_mode, const char *interval_day, const char *allow_roaming) {
    int fails = 0;
    if (remote_nv_set("fota_request_host", host) != 0) fails++;
    if (remote_nv_set("fota_request_port", port) != 0) fails++;
    if (remote_nv_set("fota_updateMode", update_mode) != 0) fails++;
    if (remote_nv_set("fota_updateIntervalDay", interval_day) != 0) fails++;
    if (remote_nv_set("fota_allowRoamingUpdate", allow_roaming) != 0) fails++;
    if (remote_nv_save() != 0) fails++;
    return fails == 0 ? 0 : -1;
}

int remote_fota_proc_log(char *out, int maxn) {
    char cmd[2600], *cp = cmd, psline[256];
    int pid = 0, running;
    char *argv[4];
    if (maxn <= 1) return -1;
    out[0] = 0;
    running = remote_fota_running(&pid, psline, (int)sizeof(psline));
    cp = append(cp, "echo '[fota] client=");
    cp = append(cp, remote_fota_client_path());
    cp = append(cp, " pid=");
    cp = append_int(cp, running ? pid : 0);
    cp = append(cp, "'\n");
    if (running && pid > 0) {
        cp = append(cp, "echo '== /proc/"); cp = append_int(cp, pid); cp = append(cp, "/cmdline =='\n");
        cp = append(cp, "tr '\\0' ' ' < /proc/"); cp = append_int(cp, pid); cp = append(cp, "/cmdline 2>/dev/null; echo\n");
        cp = append(cp, "echo '== /proc/"); cp = append_int(cp, pid); cp = append(cp, "/status =='\n");
        cp = append(cp, "grep -E '^(Name|State|Tgid|Pid|PPid|Threads|VmRSS|VmSize):' /proc/"); cp = append_int(cp, pid); cp = append(cp, "/status 2>/dev/null\n");
        cp = append(cp, "echo '== /proc/"); cp = append_int(cp, pid); cp = append(cp, "/wchan =='\n");
        cp = append(cp, "cat /proc/"); cp = append_int(cp, pid); cp = append(cp, "/wchan 2>/dev/null; echo\n");
        cp = append(cp, "echo '== threads (task/*/comm) =='\n");
        cp = append(cp, "for t in /proc/"); cp = append_int(cp, pid); cp = append(cp, "/task/*; do printf '%s ' ${t##*/}; cat $t/comm 2>/dev/null; done\n");
        cp = append(cp, "echo '== /proc/"); cp = append_int(cp, pid); cp = append(cp, "/fd =='\n");
        cp = append(cp, "ls -l /proc/"); cp = append_int(cp, pid); cp = append(cp, "/fd 2>/dev/null | head -40\n");
    } else {
        cp = append(cp, "echo '== process =='\necho '(not running)'\n");
    }
    cp = append(cp, "echo '== fota nv =='\n");
    cp = append(cp, "printf 'fota_request_host=%s\\n' \"$(nv get fota_request_host 2>/dev/null)\"\n");
    cp = append(cp, "printf 'fota_request_port=%s\\n' \"$(nv get fota_request_port 2>/dev/null)\"\n");
    cp = append(cp, "printf 'fota_updateMode=%s\\n' \"$(nv get fota_updateMode 2>/dev/null)\"\n");
    cp = append(cp, "printf 'fota_updateIntervalDay=%s\\n' \"$(nv get fota_updateIntervalDay 2>/dev/null)\"\n");
    cp = append(cp, "printf 'fota_allowRoamingUpdate=%s\\n' \"$(nv get fota_allowRoamingUpdate 2>/dev/null)\"\n");
    cp = append(cp, "printf 'fota_current_upgrade_state=%s\\n' \"$(nv get fota_current_upgrade_state 2>/dev/null)\"\n");
    cp = append(cp, "printf 'fota_new_version_state=%s\\n' \"$(nv get fota_new_version_state 2>/dev/null)\"\n");
    cp = append(cp, "printf 'fota_upgrade_selector=%s\\n' \"$(nv get fota_upgrade_selector 2>/dev/null)\"\n");
    cp = append(cp, "printf 'fota_upgrade_result=%s\\n' \"$(nv get fota_upgrade_result 2>/dev/null)\"\n");
    cp = append(cp, "printf 'fota_shell_name=%s\\n' \"$(nv get fota_shell_name 2>/dev/null)\"\n");
    cp = append(cp, "printf 'fota_version_name=%s\\n' \"$(nv get fota_version_name 2>/dev/null)\"\n");
    cp = append(cp, "printf 'cr_inner_version=%s\\n' \"$(nv get cr_inner_version 2>/dev/null)\"\n");
    cp = append(cp, "printf 'remo_fota_dev_type=%s\\n' \"$(nv get remo_fota_dev_type 2>/dev/null)\"\n");
    cp = append(cp, "echo '== /proc/sysvipc/msg (key ");
    cp = append_int(cp, REMO_FOTA_MSG_KEY);
    cp = append(cp, ") =='\n");
    cp = append(cp, "head -1 /proc/sysvipc/msg 2>/dev/null\n");
    cp = append(cp, "grep '^ *");
    cp = append_int(cp, REMO_FOTA_MSG_KEY);
    cp = append(cp, " ' /proc/sysvipc/msg 2>/dev/null\n");
    *cp = 0;
    argv[0] = "/bin/sh";
    argv[1] = "-c";
    argv[2] = cmd;
    argv[3] = 0;
    run_capture(argv, out, maxn);
    return 0;
}

/* --- QRZL cloud control (qrzl_app / qrzl_vsim) helpers --- */

#define QRZL_STATE_PATH "/etc_rw/z39_qrzl.conf"

/* qrzl_app = normal devices (MZ805/DL801 /mnt/oem/bin, DZ801 /bin);
 * qrzl_vsim = cloud SIM devices (MZ804 /mnt/oem/bin). */
static const char *const QRZL_APP_PATHS[] = {
    "/mnt/oem/bin/qrzl_app", "/bin/qrzl_app", "/sbin/qrzl_app", "/usr/bin/qrzl_app", 0
};
static const char *const QRZL_VSIM_PATHS[] = {
    "/mnt/oem/bin/qrzl_vsim", "/bin/qrzl_vsim", "/sbin/qrzl_vsim", "/usr/bin/qrzl_vsim", 0
};
static const char *const QRZL_PROCS[] = { "qrzl_app", "qrzl_vsim", 0 };

struct qrzl_fw {
    int ready;
    int found;
    int vsim;
    const char *path;
    struct qrzl_caps caps;
};
static struct qrzl_fw g_qrzl;
static char g_qrzl_nv[1536];

static void remote_qrzl_nv_scan(void) {
    char *argv[4];
    g_qrzl_nv[0] = 0;
    argv[0] = "/bin/sh";
    argv[1] = "-c";
    argv[2] = "nv show 2>/dev/null | grep -E '^(qrzl_|vsim_)'";
    argv[3] = 0;
    run_capture(argv, g_qrzl_nv, (int)sizeof(g_qrzl_nv));
}

static int remote_qrzl_nv_has(const char *key) {
    const char *p = g_qrzl_nv;
    int klen = (int)slen(key);
    while (*p) {
        if (sstarts(p, key) && p[klen] == '=') return 1;
        while (*p && *p != '\n') p++;
        if (*p == '\n') p++;
    }
    return 0;
}

static void remote_qrzl_load(void) {
    int i;
    if (g_qrzl.ready) return;
    memset(&g_qrzl, 0, (unsigned)sizeof(g_qrzl));
    g_qrzl.ready = 1;
    for (i = 0; QRZL_APP_PATHS[i]; i++) {
        if (remote_file_exists(QRZL_APP_PATHS[i])) {
            g_qrzl.found = 1;
            g_qrzl.path = QRZL_APP_PATHS[i];
            break;
        }
    }
    if (!g_qrzl.found) {
        for (i = 0; QRZL_VSIM_PATHS[i]; i++) {
            if (remote_file_exists(QRZL_VSIM_PATHS[i])) {
                g_qrzl.found = 1;
                g_qrzl.vsim = 1;
                g_qrzl.path = QRZL_VSIM_PATHS[i];
                break;
            }
        }
    }
    /* Field set = QRZL template NV keys present in this firmware union the
     * strings referenced by the installed qrzl_app/qrzl_vsim binary. */
    remote_qrzl_nv_scan();
    g_qrzl.caps.proto = remote_qrzl_nv_has("qrzl_cloud_protocol_type");
    g_qrzl.caps.http_type = remote_qrzl_nv_has("qrzl_cloud_http_request_type");
    g_qrzl.caps.http_path = remote_qrzl_nv_has("qrzl_cloud_http_path");
    g_qrzl.caps.http_interval = remote_qrzl_nv_has("qrzl_cloud_request_interval_time");
    g_qrzl.caps.http_cs = remote_qrzl_nv_has("qrzl_cloud_http_cs_result_path");
    g_qrzl.caps.mqtt_type = remote_qrzl_nv_has("qrzl_cloud_mqtt_type");
    g_qrzl.caps.mqtt_srv = remote_qrzl_nv_has("qrzl_cloud_mqtt_server");
    /* vsim_* keys only belong to the cloud-SIM binary (qrzl_vsim); some
     * qrzl_app firmwares also ship empty vsim_* template keys, so keep this
     * capability tied to the detected program instead of NV presence. */
    g_qrzl.caps.vsim = g_qrzl.vsim;
    g_qrzl.caps.auth = remote_qrzl_nv_has("qrzl_cloud_authentic_switch");
    g_qrzl.caps.disconn = remote_qrzl_nv_has("qrzl_user_net_disconn");
    g_qrzl.caps.limit = remote_qrzl_nv_has("qrzl_limit_down_speed");
    g_qrzl.caps.band = remote_qrzl_nv_has("qrzl_lte_band_auto_switch");
    g_qrzl.caps.ota_url = remote_qrzl_nv_has("qrzl_ota_check_update_status_url");
    if (g_qrzl.found) {
        const char *p = g_qrzl.path;
        if (remote_file_contains(p, "qrzl_cloud_protocol_type")) g_qrzl.caps.proto = 1;
        if (remote_file_contains(p, "qrzl_cloud_http_request_type")) g_qrzl.caps.http_type = 1;
        if (remote_file_contains(p, "qrzl_cloud_http_path")) g_qrzl.caps.http_path = 1;
        if (remote_file_contains(p, "qrzl_cloud_request_interval_time")) g_qrzl.caps.http_interval = 1;
        if (remote_file_contains(p, "qrzl_cloud_http_cs_result_path")) g_qrzl.caps.http_cs = 1;
        if (remote_file_contains(p, "qrzl_cloud_mqtt_type")) g_qrzl.caps.mqtt_type = 1;
        if (remote_file_contains(p, "qrzl_cloud_mqtt_server")) g_qrzl.caps.mqtt_srv = 1;
        if (remote_file_contains(p, "vsim_cloud_ip")) g_qrzl.caps.vsim = 1;
        if (remote_file_contains(p, "qrzl_cloud_authentic_switch")) g_qrzl.caps.auth = 1;
        if (remote_file_contains(p, "qrzl_user_net_disconn")) g_qrzl.caps.disconn = 1;
        if (remote_file_contains(p, "qrzl_limit_down_speed")) g_qrzl.caps.limit = 1;
        if (remote_file_contains(p, "qrzl_lte_band_auto_switch")) g_qrzl.caps.band = 1;
        if (remote_file_contains(p, "qrzl_ota_check_update_status_url")) g_qrzl.caps.ota_url = 1;
    }
    /* The cloud protocol selector implies the full protocol / report-type /
     * HTTP / MQTT field group: variant binaries differ in which of those keys
     * they actually implement, but the NV template is shared. */
    if (g_qrzl.caps.proto) {
        g_qrzl.caps.http_type = 1;
        g_qrzl.caps.http_path = 1;
        g_qrzl.caps.http_interval = 1;
        g_qrzl.caps.http_cs = 1;
        g_qrzl.caps.mqtt_type = 1;
        g_qrzl.caps.mqtt_srv = 1;
    }
}

int remote_qrzl_available(void) {
    remote_qrzl_load();
    return g_qrzl.found;
}

const char *remote_qrzl_prog_path(void) {
    remote_qrzl_load();
    return g_qrzl.found ? g_qrzl.path : "";
}

int remote_qrzl_is_vsim(void) {
    remote_qrzl_load();
    return g_qrzl.vsim;
}

void remote_qrzl_caps(struct qrzl_caps *c) {
    remote_qrzl_load();
    if (c) *c = g_qrzl.caps;
}

int remote_qrzl_running(int *pid, char *psline, int psz) {
    char line[256];
    int p = 0;
    if (pid) *pid = 0;
    if (psz > 0 && psline) psline[0] = 0;
    if (remote_probe_any(QRZL_PROCS, line, (int)sizeof(line), &p)) {
        remote_fill_proc(line, p, pid, psline, psz);
        return 1;
    }
    return 0;
}

static int remote_qrzl_kill_all(void) {
    int n = remote_ps_kill_grep("qrzl_app|qrzl_vsim", 15);
    sys_sleep_ms(200);
    n += remote_ps_kill_grep("qrzl_app|qrzl_vsim", 9);
    return n;
}

/* -1: no state file (stock boot behaviour), 0: disabled, 1: enabled */
int remote_qrzl_enabled_state(void) {
    char buf[128];
    int n = read_file_all(QRZL_STATE_PATH, buf, (int)sizeof(buf));
    if (n <= 0) return -1;
    if (sfind(buf, "enabled=0") >= 0) return 0;
    if (sfind(buf, "enabled=1") >= 0) return 1;
    return -1;
}

int remote_qrzl_set(const struct qrzl_set *s) {
    int fails = 0, on;
    const char *prog;
    if (!s || (seq(s->enabled, "0") != 0 && seq(s->enabled, "1") != 0)) return -1;
    remote_qrzl_load();
    on = seq(s->enabled, "1") == 0;
    if (s->protocol_type && g_qrzl.caps.proto) {
        if (remote_nv_set("qrzl_cloud_protocol_type", s->protocol_type) != 0) fails++;
    }
    if (s->http_request_type && g_qrzl.caps.http_type) {
        if (remote_nv_set("qrzl_cloud_http_request_type", s->http_request_type) != 0) fails++;
    }
    if (s->http_path && g_qrzl.caps.http_path) {
        if (remote_nv_set("qrzl_cloud_http_path", s->http_path) != 0) fails++;
    }
    if (s->request_interval && g_qrzl.caps.http_interval) {
        if (remote_nv_set("qrzl_cloud_request_interval_time", s->request_interval) != 0) fails++;
    }
    if (s->http_cs_result_path && g_qrzl.caps.http_cs) {
        if (remote_nv_set("qrzl_cloud_http_cs_result_path", s->http_cs_result_path) != 0) fails++;
    }
    if (s->mqtt_type && g_qrzl.caps.mqtt_type) {
        if (remote_nv_set("qrzl_cloud_mqtt_type", s->mqtt_type) != 0) fails++;
    }
    if (s->mqtt_server && g_qrzl.caps.mqtt_srv) {
        if (remote_nv_set("qrzl_cloud_mqtt_server", s->mqtt_server) != 0) fails++;
    }
    if (s->mqtt_username && g_qrzl.caps.mqtt_srv) {
        if (remote_nv_set("qrzl_cloud_mqtt_username", s->mqtt_username) != 0) fails++;
    }
    if (s->mqtt_password && g_qrzl.caps.mqtt_srv) {
        if (remote_nv_set("qrzl_cloud_mqtt_password", s->mqtt_password) != 0) fails++;
    }
    if (s->vsim_cloud_ip && g_qrzl.caps.vsim) {
        if (remote_nv_set("vsim_cloud_ip", s->vsim_cloud_ip) != 0) fails++;
    }
    if (s->vsim_cloud_port && g_qrzl.caps.vsim) {
        if (remote_nv_set("vsim_cloud_port", s->vsim_cloud_port) != 0) fails++;
    }
    if (s->authentic_switch && g_qrzl.caps.auth) {
        if (remote_nv_set("qrzl_cloud_authentic_switch", s->authentic_switch) != 0) fails++;
    }
    if (s->user_net_disconnect && g_qrzl.caps.disconn) {
        if (remote_nv_set("qrzl_user_net_disconn", s->user_net_disconnect) != 0) fails++;
    }
    if (s->lte_band_auto_switch && g_qrzl.caps.band) {
        if (remote_nv_set("qrzl_lte_band_auto_switch", s->lte_band_auto_switch) != 0) fails++;
    }
    if (s->limit_down_speed && g_qrzl.caps.limit) {
        if (remote_nv_set("qrzl_limit_down_speed", s->limit_down_speed) != 0) fails++;
    }
    if (s->limit_up_speed && g_qrzl.caps.limit) {
        if (remote_nv_set("qrzl_limit_up_speed", s->limit_up_speed) != 0) fails++;
    }
    if (s->ota_check_url && g_qrzl.caps.ota_url) {
        if (remote_nv_set("qrzl_ota_check_update_status_url", s->ota_check_url) != 0) fails++;
    }
    if (remote_nv_save() != 0) fails++;
    if (write_file_all(QRZL_STATE_PATH, on ? "enabled=1\n" : "enabled=0\n", 10) != 0) fails++;
    if (fails != 0) return -1;
    remote_qrzl_kill_all();
    if (on) {
        prog = remote_qrzl_prog_path();
        if (prog[0]) {
            sys_sleep_ms(50);
            if (remote_daemon_start(prog) != 0) return -1;
        }
    }
    return 0;
}

void remote_qrzl_proc_log(char *out, int maxn) {
    static char cmd[4096];
    char *cp = cmd, psline[256];
    int pid = 0, running, est;
    char *argv[4];
    if (maxn <= 1) return;
    out[0] = 0;
    running = remote_qrzl_running(&pid, psline, (int)sizeof(psline));
    est = remote_qrzl_enabled_state();
    cp = append(cp, "echo '[qrzl] prog=");
    cp = append(cp, remote_qrzl_prog_path());
    cp = append(cp, " variant=");
    cp = append(cp, remote_qrzl_is_vsim() ? "vsim" : "app");
    cp = append(cp, " enabled=");
    cp = append_int(cp, est);
    cp = append(cp, " pid=");
    cp = append_int(cp, running ? pid : 0);
    cp = append(cp, "'\n");
    if (running && pid > 0) {
        cp = append(cp, "echo '== /proc/"); cp = append_int(cp, pid); cp = append(cp, "/cmdline =='\n");
        cp = append(cp, "tr '\\0' ' ' < /proc/"); cp = append_int(cp, pid); cp = append(cp, "/cmdline 2>/dev/null; echo\n");
        cp = append(cp, "echo '== /proc/"); cp = append_int(cp, pid); cp = append(cp, "/status =='\n");
        cp = append(cp, "grep -E '^(Name|State|Tgid|Pid|PPid|Threads|VmRSS|VmSize):' /proc/"); cp = append_int(cp, pid); cp = append(cp, "/status 2>/dev/null\n");
        cp = append(cp, "echo '== /proc/"); cp = append_int(cp, pid); cp = append(cp, "/wchan =='\n");
        cp = append(cp, "cat /proc/"); cp = append_int(cp, pid); cp = append(cp, "/wchan 2>/dev/null; echo\n");
        cp = append(cp, "echo '== threads (task/*/comm) =='\n");
        cp = append(cp, "for t in /proc/"); cp = append_int(cp, pid); cp = append(cp, "/task/*; do printf '%s ' ${t##*/}; cat $t/comm 2>/dev/null; done\n");
        cp = append(cp, "echo '== /proc/"); cp = append_int(cp, pid); cp = append(cp, "/fd =='\n");
        cp = append(cp, "ls -l /proc/"); cp = append_int(cp, pid); cp = append(cp, "/fd 2>/dev/null | head -40\n");
    } else {
        cp = append(cp, "echo '== process =='\necho '(not running)'\n");
    }
    cp = append(cp, "echo '== qrzl nv =='\n");
    cp = append(cp, "for k in qrzl_cloud_protocol_type qrzl_cloud_http_request_type qrzl_cloud_http_path qrzl_cloud_request_interval_time qrzl_cloud_http_cs_result_path qrzl_cloud_mqtt_type qrzl_cloud_mqtt_server qrzl_cloud_mqtt_username qrzl_cloud_mqtt_password vsim_cloud_ip vsim_cloud_port qrzl_cloud_authentic_switch qrzl_user_net_disconn qrzl_lte_band_auto_switch qrzl_limit_down_speed qrzl_limit_up_speed qrzl_ota_check_update_status_url qrzl_version qrzl_ota; do printf '%s=' \"$k\"; nv get $k 2>/dev/null; echo; done\n");
    *cp = 0;
    argv[0] = "/bin/sh";
    argv[1] = "-c";
    argv[2] = cmd;
    argv[3] = 0;
    run_capture(argv, out, maxn);
}

void remote_qrzl_json(char *out, int maxn) {
    char proto[32], htype[40], hpath[300], ival[24], hcs[300], mtype[32];
    char msrv[160], muser[160], mpass[160], vip[80], vport[16];
    char asw[16], dis[16], bsw[16], ldown[24], lup[24], ourl[300], ver[80];
    struct qrzl_caps c;
    char *p = out;
    (void)maxn;
    if (maxn <= 0) return;
    proto[0] = htype[0] = hpath[0] = ival[0] = hcs[0] = mtype[0] = 0;
    msrv[0] = muser[0] = mpass[0] = vip[0] = vport[0] = 0;
    asw[0] = dis[0] = bsw[0] = ldown[0] = lup[0] = ourl[0] = ver[0] = 0;
    nv_get("qrzl_cloud_protocol_type", proto, (int)sizeof(proto));
    nv_get("qrzl_cloud_http_request_type", htype, (int)sizeof(htype));
    nv_get("qrzl_cloud_http_path", hpath, (int)sizeof(hpath));
    nv_get("qrzl_cloud_request_interval_time", ival, (int)sizeof(ival));
    nv_get("qrzl_cloud_http_cs_result_path", hcs, (int)sizeof(hcs));
    nv_get("qrzl_cloud_mqtt_type", mtype, (int)sizeof(mtype));
    nv_get("qrzl_cloud_mqtt_server", msrv, (int)sizeof(msrv));
    nv_get("qrzl_cloud_mqtt_username", muser, (int)sizeof(muser));
    nv_get("qrzl_cloud_mqtt_password", mpass, (int)sizeof(mpass));
    nv_get("vsim_cloud_ip", vip, (int)sizeof(vip));
    nv_get("vsim_cloud_port", vport, (int)sizeof(vport));
    nv_get("qrzl_cloud_authentic_switch", asw, (int)sizeof(asw));
    nv_get("qrzl_user_net_disconn", dis, (int)sizeof(dis));
    nv_get("qrzl_lte_band_auto_switch", bsw, (int)sizeof(bsw));
    nv_get("qrzl_limit_down_speed", ldown, (int)sizeof(ldown));
    nv_get("qrzl_limit_up_speed", lup, (int)sizeof(lup));
    nv_get("qrzl_ota_check_update_status_url", ourl, (int)sizeof(ourl));
    nv_get("qrzl_version", ver, (int)sizeof(ver));
    remote_qrzl_caps(&c);
    p = append(p, ",\"variant\":\"");
    p = append(p, remote_qrzl_is_vsim() ? "vsim" : "app");
    p = append(p, "\",\"client\":\"");
    p = append_json_esc(p, remote_qrzl_prog_path());
    p = append(p, "\",\"version\":\"");
    p = append_json_esc(p, ver);
    p = append(p, "\",\"caps\":{\"proto\":");
    p = append(p, c.proto ? "true" : "false");
    p = append(p, ",\"http_type\":");
    p = append(p, c.http_type ? "true" : "false");
    p = append(p, ",\"http_path\":");
    p = append(p, c.http_path ? "true" : "false");
    p = append(p, ",\"http_interval\":");
    p = append(p, c.http_interval ? "true" : "false");
    p = append(p, ",\"http_cs\":");
    p = append(p, c.http_cs ? "true" : "false");
    p = append(p, ",\"mqtt_type\":");
    p = append(p, c.mqtt_type ? "true" : "false");
    p = append(p, ",\"mqtt_srv\":");
    p = append(p, c.mqtt_srv ? "true" : "false");
    p = append(p, ",\"vsim\":");
    p = append(p, c.vsim ? "true" : "false");
    p = append(p, ",\"auth\":");
    p = append(p, c.auth ? "true" : "false");
    p = append(p, ",\"disconn\":");
    p = append(p, c.disconn ? "true" : "false");
    p = append(p, ",\"limit\":");
    p = append(p, c.limit ? "true" : "false");
    p = append(p, ",\"band\":");
    p = append(p, c.band ? "true" : "false");
    p = append(p, ",\"ota_url\":");
    p = append(p, c.ota_url ? "true" : "false");
    p = append(p, "},\"cfg\":{\"protocol_type\":\"");
    p = append_json_esc(p, proto);
    p = append(p, "\",\"http_request_type\":\"");
    p = append_json_esc(p, htype);
    p = append(p, "\",\"http_path\":\"");
    p = append_json_esc(p, hpath);
    p = append(p, "\",\"request_interval\":\"");
    p = append_json_esc(p, ival);
    p = append(p, "\",\"http_cs_result_path\":\"");
    p = append_json_esc(p, hcs);
    p = append(p, "\",\"mqtt_type\":\"");
    p = append_json_esc(p, mtype);
    p = append(p, "\",\"mqtt_server\":\"");
    p = append_json_esc(p, msrv);
    p = append(p, "\",\"mqtt_username\":\"");
    p = append_json_esc(p, muser);
    p = append(p, "\",\"mqtt_password\":\"");
    p = append_json_esc(p, mpass);
    p = append(p, "\",\"vsim_cloud_ip\":\"");
    p = append_json_esc(p, vip);
    p = append(p, "\",\"vsim_cloud_port\":\"");
    p = append_json_esc(p, vport);
    p = append(p, "\",\"authentic_switch\":\"");
    p = append_json_esc(p, asw);
    p = append(p, "\",\"user_net_disconnect\":\"");
    p = append_json_esc(p, dis);
    p = append(p, "\",\"lte_band_auto_switch\":\"");
    p = append_json_esc(p, bsw);
    p = append(p, "\",\"limit_down_speed\":\"");
    p = append_json_esc(p, ldown);
    p = append(p, "\",\"limit_up_speed\":\"");
    p = append_json_esc(p, lup);
    p = append(p, "\",\"ota_check_url\":\"");
    p = append_json_esc(p, ourl);
    p = append(p, "\"}");
    *p = 0;
}

/* --- ALK cloud control (iccid_check) helpers --- */

#define ALK_STATE_PATH "/etc_rw/z39_alk.conf"
#define ALK_NV_QKEY 4134
#define ALK_SERVER_KEY_N 12

static const char *const ALK_PROG_PATHS[] = {
    "/bin/iccid_check", "/sbin/iccid_check", "/usr/bin/iccid_check",
    "/usr/sbin/iccid_check", "/mnt/oem/bin/iccid_check",
    "/mnt/userdata/bin/iccid_check", 0
};
static const char *const ALK_PROCS[] = { "iccid_check", 0 };
static const char *const ALK_SERVER_KEYS[ALK_SERVER_KEY_N] = {
    "alk_serverhost", "alk_serverport", "alk_servertport",
    "alk_serverpath1", "alk_serverpath2", "alk_serverpath3", "alk_serverpath4",
    "alk_serverpath5", "alk_serverpath6", "alk_serverpath7", "alk_serverpath8",
    "alk_serverpath9"
};
static const char *const ALK_SERVER_JSON[ALK_SERVER_KEY_N] = {
    "serverhost", "serverport", "servertport",
    "serverpath1", "serverpath2", "serverpath3", "serverpath4",
    "serverpath5", "serverpath6", "serverpath7", "serverpath8", "serverpath9"
};

struct alk_fw {
    int ready;
    int found;
    const char *path;
    int nv_variant;
    int nv_ok;
    int caps[ALK_SERVER_KEY_N];
    char hard_url[200];
};
static struct alk_fw g_alk;
static u32 g_alk_req[0x914 / 4];
static u32 g_alk_rep[0x40c / 4];
static int g_alk_seq;

/* Copy src into dst, truncated to at most maxlen chars, always NUL-terminated. */
static void alk_cstr(char *dst, const char *src, int maxlen) {
    int i = 0;
    if (!src) src = "";
    while (src[i] && i < maxlen) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}

/* Talk to the ZXIC NV service (SysV message queue key 4134, same framing as
 * libnvram.so): request text = tid, seq, op, param, namespace[255],
 * key[1023], value[1023]; reply text = seq, status, value[1020].
 * op: 0 get, 1 set, 6 commit. Returns the service status (0 ok, 3 key not
 * found), or -1 when the queue is unavailable / no matching reply arrives. */
static int alk_nv_ipc(int op, const char *ns, const char *key, const char *val, int param, char *out, int outsz) {
    int q, r, tries;
    long tid = sc6(SYS_gettid, 0, 0, 0, 0, 0, 0);
    if (tid <= 0) tid = sc6(SYS_getpid, 0, 0, 0, 0, 0, 0);
    if (tid <= 0) tid = 1;
    if (out && outsz > 0) out[0] = 0;
    memset(g_alk_req, 0, (unsigned)sizeof(g_alk_req));
    g_alk_seq++;
    if (g_alk_seq <= 0) g_alk_seq = 1;
    g_alk_req[0] = 6;
    g_alk_req[1] = (u32)tid;
    g_alk_req[2] = (u32)g_alk_seq;
    g_alk_req[3] = (u32)op;
    g_alk_req[4] = (u32)param;
    alk_cstr((char *)g_alk_req + 20, ns, 254);
    alk_cstr((char *)g_alk_req + 276, key, 1022);
    alk_cstr((char *)g_alk_req + 1300, val ? val : "", 1022);
    q = (int)sc6(SYS_msgget, ALK_NV_QKEY, 0x380, 0, 0, 0, 0);
    if (q < 0) return -1;
    r = (int)sc6(SYS_msgsnd, q, (long)g_alk_req, 0x910, 0, 0, 0);
    if (r < 0) return -1;
    for (tries = 0; tries < 25; tries++) {
        memset(g_alk_rep, 0, (unsigned)sizeof(g_alk_rep));
        r = (int)sc6(SYS_msgrcv, q, (long)g_alk_rep, 0x408, tid, 0x800, 0);
        if (r >= 0) {
            if ((int)g_alk_rep[1] == g_alk_seq) {
                int st = (int)g_alk_rep[2];
                if (out && outsz > 0) {
                    const char *v = (const char *)g_alk_rep + 12;
                    int n = 0;
                    while (n < outsz - 1 && v[n]) { out[n] = v[n]; n++; }
                    out[n] = 0;
                }
                return st;
            }
            continue;
        }
        sys_sleep_ms(20);
    }
    return -1;
}

static int nv_ro_get(const char *key, char *out, int outsz) {
    return alk_nv_ipc(0, "ro", key, "", 0, out, outsz);
}
static int nv_ro_set(const char *key, const char *val) {
    return alk_nv_ipc(1, "ro", key, val, 0, 0, 0);
}
static int nv_ro_commit(void) {
    return alk_nv_ipc(6, "ro", "", "", 0, 0, 0);
}

/* Extract the first http(s) URL embedded in iccid_check (hard-coded
 * variants keep their server address there). Bare "http://" parser literals
 * are skipped because nothing printable follows them. */
static int remote_alk_find_url(const char *path, char *out, int outsz) {
    static char buf[65536];
    int n, i;
    if (outsz < 2) return 0;
    out[0] = 0;
    n = read_file_all(path, buf, (int)sizeof(buf));
    if (n < 8) return 0;
    for (i = 0; i + 8 < n; i++) {
        int pre = 0, o = 0, j;
        if (memcmp(buf + i, "http://", 7) == 0) pre = 7;
        else if (memcmp(buf + i, "https://", 8) == 0) pre = 8;
        if (!pre) continue;
        j = i;
        while (j < n && o < outsz - 1) {
            unsigned char c = (unsigned char)buf[j];
            if (c <= 0x20 || c >= 0x7f || c == '"' || c == '\'' || c == '<' || c == '>') break;
            out[o++] = (char)c;
            j++;
        }
        out[o] = 0;
        if (o > pre) return 1;
    }
    return 0;
}

static void remote_alk_load(void) {
    int i, nv_ok = 0, any_cap = 0, bin_ref = 0;
    if (g_alk.ready) return;
    memset(&g_alk, 0, (unsigned)sizeof(g_alk));
    g_alk.ready = 1;
    for (i = 0; ALK_PROG_PATHS[i]; i++) {
        if (remote_file_exists(ALK_PROG_PATHS[i])) {
            g_alk.found = 1;
            g_alk.path = ALK_PROG_PATHS[i];
            break;
        }
    }
    if (!g_alk.found) return;
    {
        int exists[ALK_SERVER_KEY_N];
        for (i = 0; i < ALK_SERVER_KEY_N; i++) {
            char tmp[128];
            int st;
            exists[i] = 0;
            if (i == 0 || nv_ok) {
                tmp[0] = 0;
                st = nv_ro_get(ALK_SERVER_KEYS[i], tmp, (int)sizeof(tmp));
                if (st >= 0) {
                    nv_ok = 1;
                    if (st == 0) exists[i] = 1;
                } else if (!nv_ok) {
                    break; /* NV service unreachable: stop probing, use binary refs */
                }
            }
        }
        for (i = 0; i < ALK_SERVER_KEY_N; i++) {
            int cap;
            /* Only keys actually present in the ro NV namespace can be
             * persisted by a commit; fall back to the binary's referenced
             * strings when the NV service cannot be reached at all. */
            if (nv_ok) cap = exists[i];
            else cap = remote_file_contains(g_alk.path, ALK_SERVER_KEYS[i]);
            g_alk.caps[i] = cap;
            if (cap) any_cap = 1;
        }
    }
    if (remote_file_contains(g_alk.path, "alk_serverhost") ||
        remote_file_contains(g_alk.path, "alk_serverpath")) bin_ref = 1;
    g_alk.nv_ok = nv_ok;
    if (any_cap || bin_ref) {
        g_alk.nv_variant = 1;
    } else {
        g_alk.nv_variant = 0;
        remote_alk_find_url(g_alk.path, g_alk.hard_url, (int)sizeof(g_alk.hard_url));
    }
}

int remote_alk_available(void) {
    remote_alk_load();
    return g_alk.found;
}

const char *remote_alk_prog_path(void) {
    remote_alk_load();
    return g_alk.found ? g_alk.path : "";
}

int remote_alk_is_nv(void) {
    remote_alk_load();
    return g_alk.nv_variant;
}

void remote_alk_caps(struct alk_caps *c) {
    int i;
    if (!c) return;
    remote_alk_load();
    memset(c, 0, (unsigned)sizeof(*c));
    c->serverhost = g_alk.caps[0];
    c->serverport = g_alk.caps[1];
    c->servertport = g_alk.caps[2];
    for (i = 0; i < 9; i++) c->serverpath[i] = g_alk.caps[3 + i];
}

int remote_alk_running(int *pid, char *psline, int psz) {
    char line[256];
    int p = 0;
    if (pid) *pid = 0;
    if (psz > 0 && psline) psline[0] = 0;
    if (remote_probe_any(ALK_PROCS, line, (int)sizeof(line), &p)) {
        remote_fill_proc(line, p, pid, psline, psz);
        return 1;
    }
    return 0;
}

static int remote_alk_kill_all(void) {
    int n = remote_ps_kill_grep("iccid_check", 15);
    sys_sleep_ms(200);
    n += remote_ps_kill_grep("iccid_check", 9);
    return n;
}

/* -1: no state file (stock boot behaviour), 0: disabled, 1: enabled */
int remote_alk_enabled_state(void) {
    char buf[128];
    int n = read_file_all(ALK_STATE_PATH, buf, (int)sizeof(buf));
    if (n <= 0) return -1;
    if (sfind(buf, "enabled=0") >= 0) return 0;
    if (sfind(buf, "enabled=1") >= 0) return 1;
    return -1;
}

int remote_alk_set(const struct alk_set *s) {
    int fails = 0, on, wrote = 0, i;
    const char *prog;
    if (!s || (seq(s->enabled, "0") != 0 && seq(s->enabled, "1") != 0)) return -1;
    remote_alk_load();
    on = seq(s->enabled, "1") == 0;
    for (i = 0; i < ALK_SERVER_KEY_N; i++) {
        const char *v;
        if (i == 0) v = s->serverhost;
        else if (i == 1) v = s->serverport;
        else if (i == 2) v = s->servertport;
        else v = s->serverpath[i - 3];
        if (!v || !g_alk.caps[i]) continue;
        if (nv_ro_set(ALK_SERVER_KEYS[i], v) != 0) fails++;
        wrote = 1;
    }
    if (wrote && nv_ro_commit() != 0) fails++;
    if (write_file_all(ALK_STATE_PATH, on ? "enabled=1\n" : "enabled=0\n", 10) != 0) fails++;
    if (fails != 0) return -1;
    remote_alk_kill_all();
    if (on) {
        prog = remote_alk_prog_path();
        if (prog[0]) {
            sys_sleep_ms(50);
            if (remote_daemon_start(prog) != 0) return -1;
        }
    }
    return 0;
}

void remote_alk_proc_log(char *out, int maxn) {
    static char cmd[4096];
    char *cp = cmd, psline[256];
    int pid = 0, running, est;
    char *argv[4];
    if (maxn <= 1) return;
    out[0] = 0;
    running = remote_alk_running(&pid, psline, (int)sizeof(psline));
    est = remote_alk_enabled_state();
    cp = append(cp, "echo '[alk] prog=");
    cp = append(cp, remote_alk_prog_path());
    cp = append(cp, " variant=");
    cp = append(cp, remote_alk_is_nv() ? "nv" : "hardcoded");
    cp = append(cp, " enabled=");
    cp = append_int(cp, est);
    cp = append(cp, " pid=");
    cp = append_int(cp, running ? pid : 0);
    cp = append(cp, "'\n");
    if (running && pid > 0) {
        cp = append(cp, "echo '== /proc/"); cp = append_int(cp, pid); cp = append(cp, "/cmdline =='\n");
        cp = append(cp, "tr '\\0' ' ' < /proc/"); cp = append_int(cp, pid); cp = append(cp, "/cmdline 2>/dev/null; echo\n");
        cp = append(cp, "echo '== /proc/"); cp = append_int(cp, pid); cp = append(cp, "/status =='\n");
        cp = append(cp, "grep -E '^(Name|State|Tgid|Pid|PPid|Threads|VmRSS|VmSize):' /proc/"); cp = append_int(cp, pid); cp = append(cp, "/status 2>/dev/null\n");
        cp = append(cp, "echo '== /proc/"); cp = append_int(cp, pid); cp = append(cp, "/wchan =='\n");
        cp = append(cp, "cat /proc/"); cp = append_int(cp, pid); cp = append(cp, "/wchan 2>/dev/null; echo\n");
        cp = append(cp, "echo '== threads (task/*/comm) =='\n");
        cp = append(cp, "for t in /proc/"); cp = append_int(cp, pid); cp = append(cp, "/task/*; do printf '%s ' ${t##*/}; cat $t/comm 2>/dev/null; done\n");
        cp = append(cp, "echo '== /proc/"); cp = append_int(cp, pid); cp = append(cp, "/fd =='\n");
        cp = append(cp, "ls -l /proc/"); cp = append_int(cp, pid); cp = append(cp, "/fd 2>/dev/null | head -40\n");
    } else {
        cp = append(cp, "echo '== process =='\necho '(not running)'\n");
    }
    cp = append(cp, "echo '== alk nv (ro) =='\n");
    cp = append(cp, "for k in alk_serverhost alk_serverport alk_servertport alk_serverpath1 alk_serverpath2 alk_serverpath3 alk_serverpath4 alk_serverpath5 alk_serverpath6 alk_serverpath7 alk_serverpath8 alk_serverpath9; do printf '%s=' \"$k\"; nv getro $k 2>/dev/null; echo; done\n");
    cp = append(cp, "echo '== gate (ro) =='\n");
    cp = append(cp, "printf 'factory_flag='; nv getro factory_flag 2>/dev/null; echo\n");
    cp = append(cp, "printf 'test_flag='; nv getro test_flag 2>/dev/null; echo\n");
    *cp = 0;
    argv[0] = "/bin/sh";
    argv[1] = "-c";
    argv[2] = cmd;
    argv[3] = 0;
    run_capture(argv, out, maxn);
}

void remote_alk_json(char *out, int maxn) {
    char *p = out;
    int i;
    if (maxn <= 0) return;
    remote_alk_load();
    p = append(p, ",\"variant\":\"");
    p = append(p, g_alk.nv_variant ? "nv" : "hardcoded");
    p = append(p, "\",\"client\":\"");
    p = append_json_esc(p, g_alk.found ? g_alk.path : "");
    p = append(p, "\",\"hardcoded_url\":\"");
    p = append_json_esc(p, g_alk.nv_variant ? "" : g_alk.hard_url);
    p = append(p, "\",\"caps\":{");
    for (i = 0; i < ALK_SERVER_KEY_N; i++) {
        if (i) p = append(p, ",");
        p = append(p, "\"");
        p = append(p, ALK_SERVER_JSON[i]);
        p = append(p, "\":");
        p = append(p, g_alk.caps[i] ? "true" : "false");
    }
    p = append(p, "},\"cfg\":{");
    for (i = 0; i < ALK_SERVER_KEY_N; i++) {
        char val[128];
        val[0] = 0;
        if (g_alk.caps[i]) {
            if (nv_ro_get(ALK_SERVER_KEYS[i], val, (int)sizeof(val)) != 0) val[0] = 0;
        }
        if (i) p = append(p, ",");
        p = append(p, "\"");
        p = append(p, ALK_SERVER_JSON[i]);
        p = append(p, "\":\"");
        p = append_json_esc(p, val);
        p = append(p, "\"");
    }
    p = append(p, "}");
    *p = 0;
}
