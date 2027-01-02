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

int strncasecmp_ascii(const char *a, const char *b, int n);

/* MQTT client field validation (visible ASCII without spaces, bounded length). */
static int mqtt_ident_valid(const char *s, int maxlen) {
    int n = 0;
    if (!s || !*s) return 0;
    while (*s) {
        unsigned char c = (unsigned char)*s++;
        if (c < 0x21 || c > 0x7e) return 0;
        n++;
    }
    return n <= maxlen;
}

static int mqtt_table_valid(const char *s) {
    int n = 0, tok = 0, val = 0;
    if (!s || !*s) return 0;
    while (*s) {
        char c = *s++;
        n++;
        if (n > 127) return 0;
        if (c >= '0' && c <= '9') {
            val = val * 10 + (c - '0');
            if (val > 45) return 0;
            tok = 1;
        } else if (c == ',') {
            if (!tok || val < 1 || val > 45) return 0;
            tok = 0;
            val = 0;
        } else {
            return 0;
        }
    }
    return tok && val >= 1 && val <= 45;
}

static int mqtt_report_valid(const char *s) {
    long v;
    if (!digits_only(s, 1, 8)) return 0;
    v = parse_dec(s);
    return v >= 10 && v <= 29999999;
}

/* Secondary-auth whitelist: empty or semicolon-separated 17-char MACs
 * (AA-BB-CC-DD-EE-FF or AA:BB:CC:DD:EE:FF), total length <= 799 bytes. */
static int auth_mac_token_valid(const char *s, int len) {
    int i, sep = 0;
    if (len != 17 || !s) return 0;
    for (i = 0; i < 17; i += 3) {
        char c;
        if (hex_val(s[i]) < 0 || hex_val(s[i + 1]) < 0) return 0;
        if (i + 2 < 17) {
            c = s[i + 2];
            if (c != ':' && c != '-') return 0;
            if (i == 0) sep = c;
            else if (c != sep) return 0;
        }
    }
    return 1;
}

static int auth_whitelist_valid(const char *s) {
    int n, i, start;
    if (!s || !*s) return 1;
    n = (int)slen(s);
    if (n > 799) return 0;
    i = 0;
    while (i < n) {
        start = i;
        while (i < n && s[i] != ';') i++;
        if (!auth_mac_token_valid(s + start, i - start)) return 0;
        if (i < n) {
            i++;
            if (i >= n) return 0;
        }
    }
    return 1;
}

/* QRZL cloud-control field validation. */
static const char *const QRZL_PROTO_TYPES[] = {
    "", "NONE", "HTTP", "MQTT", "XUNYOU_MQTT", "XLX", "HMM_MQTT", "QC_HTTP_POST", "CS_HTTP", 0
};
static const char *const QRZL_HTTP_TYPES[] = {
    "", "QICHENG", "XUNJI", "MY", "LD", "JIULING", "XINPU", "XUNYOU", 0
};
static const char *const QRZL_MQTT_TYPES[] = { "", "MQTT_TYPE_1", "KY", "XUNYOU", 0 };

static int qrzl_enum_ok(const char *s, const char *const *opts) {
    int i;
    for (i = 0; opts[i]; i++) { if (seq(s, opts[i]) == 0) return 1; }
    return 0;
}

static int qrzl_ident_ok(const char *s, int maxlen, int allow_empty) {
    int n = 0;
    if (!s || !*s) return allow_empty;
    while (*s) {
        unsigned char c = (unsigned char)*s++;
        if (c < 0x21 || c > 0x7e) return 0;
        n++;
    }
    return n <= maxlen;
}

/* Accept the current NV value even when it is outside the allowed list, so
 * saving an untouched page never fails on legacy/out-of-range values. */
static int qrzl_same_cur(const char *nvkey, const char *val) {
    char cur[48];
    cur[0] = 0;
    nv_get(nvkey, cur, (int)sizeof(cur));
    return cur[0] && seq(cur, val) == 0;
}

/* ALK (iccid_check) field validation. Empty values are accepted so clearing a
 * field is possible; non-empty server hosts are limited to hostname/IP chars
 * and API paths must start with '/'. Both fit the 64-byte NV buffers. */
static int alk_host_ok(const char *s) {
    int n = 0;
    if (!s || !*s) return 1;
    while (*s) {
        unsigned char c = (unsigned char)*s++;
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              c == '.' || c == '-' || c == '_')) return 0;
        n++;
    }
    return n <= 63;
}
static int alk_path_ok(const char *s) {
    int n = 0;
    if (!s || !*s) return 1;
    if (s[0] != '/') return 0;
    while (*s) {
        unsigned char c = (unsigned char)*s++;
        if (c < 0x21 || c > 0x7e) return 0;
        n++;
    }
    return n <= 63;
}

/* Discard unread request body so the error response is not lost to a TCP reset. */
static void drain_body(int cfd, const char *body, int buffered, int total) {
    char sink[2048];
    int left = total - buffered;
    if (left <= 0) return;
    if (left > 8 * 1024 * 1024) return;
    while (left > 0) {
        int want = left > (int)sizeof(sink) ? (int)sizeof(sink) : left;
        long r = sys_read(cfd, sink, (unsigned)want);
        if (r <= 0) break;
        left -= (int)r;
    }
}

/* adbd control status fields (shared by GET /adbd/status and POST /adbd/set):
 * effective wireless port prefers persist.adb.tcp.port, falls back to service.adb.tcp.port */
static char *adbd_status_json(char *jp, int running, const char *svc, const char *pers) {
    char port[16];
    int enabled = 0, pv = 0;
    port[0] = 0;
    if (pers[0] && digits_only(pers, 1, 5) && (pv = (int)parse_dec(pers)) >= 1 && pv <= 65535) {
        enabled = 1;
        memcpy(port, pers, (unsigned)slen(pers) + 1);
    } else if (svc[0] && digits_only(svc, 1, 5) && (pv = (int)parse_dec(svc)) >= 1 && pv <= 65535) {
        enabled = 1;
        memcpy(port, svc, (unsigned)slen(svc) + 1);
    }
    jp = append(jp, "\"adbd\":");
    jp = append(jp, running ? "true" : "false");
    jp = append(jp, ",\"service_port\":\"");
    jp = append_json_esc(jp, svc);
    jp = append(jp, "\",\"persist_port\":\"");
    jp = append_json_esc(jp, pers);
    jp = append(jp, "\",\"tcp_enabled\":");
    jp = append(jp, enabled ? "true" : "false");
    jp = append(jp, ",\"tcp_port\":\"");
    jp = append_json_esc(jp, port);
    jp = append(jp, "\"");
    return jp;
}

void handle_client(int cfd, const char *client_ip) {
    static char req[8192];
    long n = 0;
    char *hdr_end = 0;
    char *sp1, *sp2, *method, *target, *query = 0;
    char *body = 0;
    int content_len = 0;
    char proto[16];
    char path[128];
    int i;

    for (;;) {
        long r;
        if (n >= (long)sizeof(req) - 1) break;
        r = sys_read(cfd, req + n, (unsigned)(sizeof(req) - 1 - n));
        if (r <= 0) break;
        n += r;
        req[n] = 0;
        hdr_end = 0;
        for (i = 0; i + 3 < (int)n; i++) if (req[i]=='\r' && req[i+1]=='\n' && req[i+2]=='\r' && req[i+3]=='\n') { hdr_end = req + i + 4; break; }
        if (hdr_end) {
            char *cl = 0;
            /* content-length */
            {
                char *p = req;
                while (p < hdr_end) {
                    if ((p == req || p[-1] == '\n') && (p[0]=='C' || p[0]=='c') && !strncasecmp_ascii(p, "content-length:", 15)) {
                        cl = p + 15;
                        break;
                    }
                    p++;
                }
            }
            if (cl) { content_len = 0; while (*cl == ' ' || *cl == '\t') cl++; while (is_digit(*cl)) { content_len = content_len * 10 + (*cl - '0'); cl++; } }
            if ((long)(hdr_end - req) + content_len <= n) break;
        }
    }
    if (!hdr_end) { sys_close(cfd); return; }
    body = hdr_end;
    req[n] = 0;

    /* parse request line */
    method = req;
    sp1 = req;
    while (*sp1 && *sp1 != ' ') sp1++;
    if (!*sp1) { sys_close(cfd); return; }
    *sp1 = 0;
    sp2 = sp1 + 1;
    while (*sp2 && *sp2 != ' ') sp2++;
    if (*sp2) *sp2 = 0;
    target = sp1 + 1;
    if (slen(target) >= sizeof(path)) { sys_close(cfd); return; }
    memcpy(path, target, slen(target) + 1);
    for (i = 0; path[i]; i++) {
        if (path[i] == '?') { query = path + i + 1; path[i] = 0; break; }
    }
    /* keep method upper */
    (void)proto;

    if (seq(method, "OPTIONS") == 0) { send_204(cfd); sys_close(cfd); return; }

    if (seq(method, "GET") == 0 && seq(path, "/auth/status") == 0) {
        char json[512], *jp = json;
        long now = sys_time();
        int logged = auth_peek(client_ip) ? 1 : 0;
        int attempts = auth_login_attempts();
        int lock_left = auth_lock_left(now);
        int lock_time = auth_login_lock_time(now);
        jp = append(jp, "{\"result\":\"success\",\"login\":");
        jp = append(jp, logged ? "true" : "false");
        jp = append(jp, ",\"timeout\":");
        jp = append_int(jp, AUTH_TIMEOUT_SEC);
        jp = append(jp, ",\"attempts_left\":");
        jp = append_int(jp, attempts);
        jp = append(jp, ",\"locked\":");
        jp = append(jp, lock_left > 0 ? "true" : "false");
        jp = append(jp, ",\"lock_remaining\":");
        jp = append_int(jp, lock_left);
        jp = append(jp, ",\"psw_fail_num_str\":\"");
        jp = append_int(jp, attempts);
        jp = append(jp, "\",\"login_lock_time\":\"");
        jp = append_int(jp, lock_time);
        jp = append(jp, "\"");
        jp = append(jp, ",\"version\":\"");
        jp = append(jp, Z39_VERSION);
        jp = append(jp, "\",\"project\":\"");
        jp = append(jp, Z39_PROJECT_URL);
        jp = append(jp, "\",\"banner\":\"");
        jp = append(jp, Z39_BANNER);
        jp = append(jp, "\"}");
        *jp = 0;
        send_json(cfd, 200, json);
        sys_close(cfd); return;
    }

    if (seq(method, "POST") == 0 && seq(path, "/auth/login") == 0) {
        char pw[128];
        char json[320], *jp;
        long now;
        int att = 0, lock = 0, left;
        pw[0] = 0;
        if (query) get_param(query, "password", pw, (int)sizeof(pw));
        if (!pw[0] && body) get_param(body, "password", pw, (int)sizeof(pw));
        if (!pw[0]) { send_err(cfd, "missing_password"); sys_close(cfd); return; }
        now = sys_time();
        if (!auth_login_guard(now, &att, &lock)) {
            logmsg("[z39webd] login locked\n");
            jp = json;
            jp = append(jp, "{\"result\":\"failure\",\"error\":\"account_locked\",\"locked\":true,\"attempts_left\":0,\"lock_remaining\":");
            jp = append_int(jp, lock);
            jp = append(jp, "}");
            *jp = 0;
            send_json(cfd, 200, json);
            sys_close(cfd); return;
        }
        if (!auth_verify_password(pw)) {
            left = auth_login_failed();
            lock = left <= 0 ? auth_lock_left(now) : 0;
            logmsg("[z39webd] login failed\n");
            jp = json;
            jp = append(jp, "{\"result\":\"failure\",\"error\":\"invalid_password\",\"locked\":");
            jp = append(jp, left <= 0 ? "true" : "false");
            jp = append(jp, ",\"attempts_left\":");
            jp = append_int(jp, left);
            jp = append(jp, ",\"lock_remaining\":");
            jp = append_int(jp, lock);
            jp = append(jp, "}");
            *jp = 0;
            send_json(cfd, 200, json);
            sys_close(cfd); return;
        }
        if (auth_login_session(client_ip, now) != 0) {
            send_err(cfd, "write_failed");
            sys_close(cfd); return;
        }
        logmsg("[z39webd] login ok\n");
        send_json(cfd, 200, "{\"result\":\"success\",\"login\":true,\"timeout\":600,\"attempts_left\":5}");
        sys_close(cfd); return;
    }

    if (seq(method, "POST") == 0 && seq(path, "/auth/logout") == 0) {
        auth_logout_session();
        logmsg("[z39webd] logout\n");
        send_json(cfd, 200, "{\"result\":\"success\"}");
        sys_close(cfd); return;
    }

    if (seq(method, "GET") == 0 && seq(path, "/loginpage/config") == 0) {
        struct lp_config cfg;
        char json[1200], *jp = json;
        lp_config_load(&cfg);
        jp = append(jp, "{\"result\":\"success\",\"user\":\"");
        jp = append_json_esc(jp, cfg.user);
        jp = append(jp, "\",\"mate\":\"");
        jp = append_json_esc(jp, cfg.mate);
        jp = append(jp, "\",\"hint1\":\"");
        jp = append_json_esc(jp, cfg.hint1);
        jp = append(jp, "\",\"hint2\":\"");
        jp = append_json_esc(jp, cfg.hint2);
        jp = append(jp, "\",\"theme\":\"");
        jp = append_json_esc(jp, cfg.theme);
        jp = append(jp, "\",\"stripes\":");
        jp = append(jp, cfg.stripes ? "true" : "false");
        jp = append(jp, ",\"has_avatar\":");
        jp = append(jp, lp_has_avatar() ? "true" : "false");
        jp = append(jp, ",\"has_bg\":");
        jp = append(jp, lp_has_bg() ? "true" : "false");
        jp = append(jp, "}");
        *jp = 0;
        send_json(cfd, 200, json);
        sys_close(cfd); return;
    }

    if (seq(method, "GET") == 0 && seq(path, "/loginpage/avatar") == 0) {
        if (!lp_avatar_serve(cfd)) send_err(cfd, "not_found");
        sys_close(cfd); return;
    }

    if (seq(method, "GET") == 0 && seq(path, "/loginpage/bg") == 0) {
        if (!lp_bg_serve(cfd)) send_err(cfd, "not_found");
        sys_close(cfd); return;
    }

    if (seq(method, "POST") == 0 && seq(path, "/loginpage/set") == 0) {
        struct lp_config cfg;
        char user[64], mate[64], h1[192], h2[192], th[16], st[8];
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        user[0] = mate[0] = h1[0] = h2[0] = th[0] = st[0] = 0;
        if (query) {
            get_param(query, "user", user, (int)sizeof(user));
            get_param(query, "mate", mate, (int)sizeof(mate));
            get_param(query, "hint1", h1, (int)sizeof(h1));
            get_param(query, "hint2", h2, (int)sizeof(h2));
            get_param(query, "theme", th, (int)sizeof(th));
            get_param(query, "stripes", st, (int)sizeof(st));
        }
        if (!user[0] && body) {
            get_param(body, "user", user, (int)sizeof(user));
            get_param(body, "mate", mate, (int)sizeof(mate));
            get_param(body, "hint1", h1, (int)sizeof(h1));
            get_param(body, "hint2", h2, (int)sizeof(h2));
            get_param(body, "theme", th, (int)sizeof(th));
            get_param(body, "stripes", st, (int)sizeof(st));
        }
        lp_trim_text(user); lp_trim_text(mate); lp_trim_text(h1); lp_trim_text(h2); lp_trim_text(th);
        if (!lp_text_valid(user, 48, 0)) { send_err(cfd, "invalid_user"); sys_close(cfd); return; }
        if (!lp_text_valid(mate, 48, 0)) { send_err(cfd, "invalid_mate"); sys_close(cfd); return; }
        if (!lp_text_valid(h1, 160, 0) || !lp_text_valid(h2, 160, 1)) { send_err(cfd, "invalid_hint"); sys_close(cfd); return; }
        if (!lp_theme_valid(th)) { send_err(cfd, "invalid_theme"); sys_close(cfd); return; }
        lp_theme_normalize(th);
        if (seq(st, "0") != 0 && seq(st, "1") != 0) { send_err(cfd, "invalid_stripes"); sys_close(cfd); return; }
        lp_config_defaults(&cfg);
        memcpy(cfg.user, user, slen(user) + 1);
        memcpy(cfg.mate, mate, slen(mate) + 1);
        memcpy(cfg.hint1, h1, slen(h1) + 1);
        memcpy(cfg.hint2, h2, slen(h2) + 1);
        memcpy(cfg.theme, th, slen(th) + 1);
        cfg.stripes = (seq(st, "1") == 0) ? 1 : 0;
        if (lp_config_save(&cfg) != 0) {
            send_err(cfd, "write_failed");
            sys_close(cfd); return;
        }
        logmsg("[z39webd] loginpage set ok\n");
        send_json(cfd, 200, "{\"result\":\"success\"}");
        sys_close(cfd); return;
    }

    if (seq(method, "POST") == 0 && seq(path, "/loginpage/reset") == 0) {
        struct lp_config cfg;
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        lp_config_defaults(&cfg);
        if (lp_config_save(&cfg) != 0) { send_err(cfd, "write_failed"); sys_close(cfd); return; }
        lp_avatar_remove();
        lp_bg_remove();
        logmsg("[z39webd] loginpage reset ok\n");
        send_json(cfd, 200, "{\"result\":\"success\"}");
        sys_close(cfd); return;
    }

    if (seq(method, "POST") == 0 && seq(path, "/loginpage/avatar/delete") == 0) {
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        lp_avatar_remove();
        logmsg("[z39webd] loginpage avatar reset\n");
        send_json(cfd, 200, "{\"result\":\"success\"}");
        sys_close(cfd); return;
    }

    if (seq(method, "POST") == 0 && seq(path, "/loginpage/bg/delete") == 0) {
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        lp_bg_remove();
        logmsg("[z39webd] loginpage bg reset\n");
        send_json(cfd, 200, "{\"result\":\"success\"}");
        sys_close(cfd); return;
    }

    if (seq(method, "POST") == 0 && seq(path, "/loginpage/avatar") == 0) {
        int buffered, rc;
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        if (content_len <= 0) { send_err(cfd, "invalid_image"); sys_close(cfd); return; }
        buffered = (int)(n - (long)(body - req));
        if (content_len > LP_AVATAR_MAX) { drain_body(cfd, body, buffered, content_len); send_err(cfd, "avatar_too_large"); sys_close(cfd); return; }
        rc = lp_avatar_store_body(cfd, body, buffered, content_len);
        if (rc == 0) {
            logmsg("[z39webd] loginpage avatar ok\n");
            send_json(cfd, 200, "{\"result\":\"success\"}");
        } else if (rc == -2) {
            send_err(cfd, "avatar_too_large");
        } else if (rc == -3) {
            send_err(cfd, "invalid_image");
        } else {
            send_err(cfd, "upload_failed");
        }
        sys_close(cfd); return;
    }

    if (seq(method, "POST") == 0 && seq(path, "/loginpage/bg") == 0) {
        int buffered, rc;
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        if (content_len <= 0) { send_err(cfd, "invalid_image"); sys_close(cfd); return; }
        buffered = (int)(n - (long)(body - req));
        if (content_len > LP_BG_MAX) { drain_body(cfd, body, buffered, content_len); send_err(cfd, "bg_too_large"); sys_close(cfd); return; }
        rc = lp_bg_store_body(cfd, body, buffered, content_len);
        if (rc == 0) {
            logmsg("[z39webd] loginpage bg ok\n");
            send_json(cfd, 200, "{\"result\":\"success\"}");
        } else if (rc == -2) {
            send_err(cfd, "bg_too_large");
        } else if (rc == -3) {
            send_err(cfd, "invalid_image");
        } else {
            send_err(cfd, "upload_failed");
        }
        sys_close(cfd); return;
    }

    if (seq(method, "GET") == 0 && seq(path, "/optimize/status") == 0) {
        char json[128], *jp = json;
        int fota = (remote_mode() == REMOTE_MODE_REMO && remote_fota_available());
        jp = append(jp, "{\"result\":\"success\",\"profile\":\"");
        jp = append_json_esc(jp, optimize_active());
        jp = append(jp, "\",\"remote\":\"");
        jp = append_json_esc(jp, remote_mode_name());
        jp = append(jp, "\",\"fota\":");
        jp = append(jp, fota ? "true" : "false");
        jp = append(jp, "}");
        *jp = 0;
        send_json(cfd, 200, json);
        sys_close(cfd); return;
    }

    if (seq(method, "GET") == 0 && seq(path, "/update/status") == 0) {
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        send_json(cfd, 200, update_status_json());
        sys_close(cfd); return;
    }

    if (seq(method, "POST") == 0 && seq(path, "/update/check") == 0) {
        int r;
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        r = update_trigger_check();
        if (r == -2) { send_err(cfd, "busy"); }
        else if (r != 0) { send_err(cfd, "trigger_failed"); }
        else { send_json(cfd, 200, "{\"result\":\"success\",\"state\":\"checking\"}"); }
        sys_close(cfd); return;
    }

    if (seq(method, "GET") == 0 && seq(path, "/remote/status") == 0) {
        static char rlog[4097];
        static char rjson[32768];
        char *jp = rjson;
        char en[8], name[160], uri[200], port[16], psline[256];
        const char *state;
        const char *mode_name = "szxf";
        const char *gen_name = "";
        int pid = 0, running, starting, avail, mode, enabled_bool, mqtt_avail = 0, auth_avail = 0;
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        mode = remote_mode();
        if (mode == REMOTE_MODE_NONE) { send_err(cfd, "not_supported"); sys_close(cfd); return; }
        en[0] = name[0] = uri[0] = port[0] = psline[0] = 0;
        rlog[0] = 0;
        if (mode == REMOTE_MODE_REMO) {
            mode_name = "remo";
            gen_name = remote_remo_gen_name();
            mqtt_avail = remote_mqtt_available();
            auth_avail = remote_auth_available();
            nv_get("remo_dm_request_host", name, (int)sizeof(name));
            nv_get("remo_dm_request_path", uri, (int)sizeof(uri));
            nv_get("remo_dm_request_port", port, (int)sizeof(port));
            avail = remote_remo_available();
            starting = 0;
            running = avail ? remote_remo_dm_running(&pid, psline, (int)sizeof(psline)) : 0;
            state = running ? "running" : "stopped";
            enabled_bool = remote_remo_enabled();
            remote_remo_proc_log(rlog, (int)sizeof(rlog));
        } else if (mode == REMOTE_MODE_QRZL) {
            int est;
            mode_name = "qrzl";
            avail = remote_qrzl_available();
            starting = 0;
            running = avail ? remote_qrzl_running(&pid, psline, (int)sizeof(psline)) : 0;
            state = running ? "running" : "stopped";
            est = remote_qrzl_enabled_state();
            enabled_bool = (est >= 0) ? (est == 1) : running;
            remote_qrzl_proc_log(rlog, (int)sizeof(rlog));
        } else if (mode == REMOTE_MODE_ALK) {
            int est;
            mode_name = "alk";
            avail = remote_alk_available();
            starting = 0;
            running = avail ? remote_alk_running(&pid, psline, (int)sizeof(psline)) : 0;
            state = running ? "running" : "stopped";
            est = remote_alk_enabled_state();
            enabled_bool = (est >= 0) ? (est == 1) : running;
            remote_alk_proc_log(rlog, (int)sizeof(rlog));
        } else {
            nv_get("terminal_mgmt_enable", en, (int)sizeof(en));
            nv_get("TM_SERVER_NAME", name, (int)sizeof(name));
            nv_get("URI_FIELD", uri, (int)sizeof(uri));
            nv_get("TM_SERVER_PORT", port, (int)sizeof(port));
            {
                int tfd = (int)sc6(SYS_open, (long)"/bin/terminal_mgmt", 0, 0, 0, 0, 0);
                avail = tfd >= 0;
                if (tfd >= 0) sys_close(tfd);
            }
            running = remote_probe(psline, (int)sizeof(psline), &pid);
            starting = tm_starting();
            if (running) state = starting ? "starting" : "running";
            else state = starting ? "starting" : "stopped";
            tm_log_tail(rlog, (int)sizeof(rlog));
            enabled_bool = seq(en, "1") == 0;
        }
        jp = append(jp, "{\"result\":\"success\",\"mode\":\"");
        jp = append(jp, mode_name);
        if (gen_name[0]) {
            jp = append(jp, "\",\"gen\":\"");
            jp = append(jp, gen_name);
        }
        jp = append(jp, "\",\"available\":");
        jp = append(jp, avail ? "true" : "false");
        jp = append(jp, ",\"mqtt\":");
        jp = append(jp, mqtt_avail ? "true" : "false");
        jp = append(jp, ",\"auth\":");
        jp = append(jp, auth_avail ? "true" : "false");
        jp = append(jp, ",\"enabled\":");
        jp = append(jp, enabled_bool ? "true" : "false");
        jp = append(jp, ",\"server_name\":\"");
        jp = append_json_esc(jp, name);
        jp = append(jp, "\",\"uri_field\":\"");
        jp = append_json_esc(jp, uri);
        jp = append(jp, "\",\"server_port\":\"");
        jp = append_json_esc(jp, port);
        jp = append(jp, "\",\"state\":\"");
        jp = append(jp, state);
        jp = append(jp, "\",\"pid\":");
        jp = append_int(jp, running ? pid : 0);
        jp = append(jp, ",\"ps\":\"");
        jp = append_json_esc(jp, running ? psline : "");
        jp = append(jp, "\"");
        if (mode == REMOTE_MODE_QRZL) {
            static char qx[6144];
            remote_qrzl_json(qx, (int)sizeof(qx));
            jp = append(jp, qx);
        } else if (mode == REMOTE_MODE_ALK) {
            static char ax[6144];
            remote_alk_json(ax, (int)sizeof(ax));
            jp = append(jp, ax);
        }
        jp = append(jp, ",\"log\":\"");
        jp = append_json_esc(jp, rlog);
        jp = append(jp, "\"}");
        *jp = 0;
        send_json(cfd, 200, rjson);
        sys_close(cfd); return;
    }

    if (seq(method, "POST") == 0 && seq(path, "/remote/set") == 0) {
        char en[8], name[160], uri[200], port[16], psline[256];
        long pv;
        int was, tpid = 0, mode;
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        mode = remote_mode();
        if (mode == REMOTE_MODE_NONE) { send_err(cfd, "not_supported"); sys_close(cfd); return; }
        en[0] = name[0] = uri[0] = port[0] = psline[0] = 0;
        if (query) {
            get_param(query, "enabled", en, (int)sizeof(en));
            get_param(query, "server_name", name, (int)sizeof(name));
            get_param(query, "uri_field", uri, (int)sizeof(uri));
            get_param(query, "server_port", port, (int)sizeof(port));
        }
        if (body) {
            if (!en[0]) get_param(body, "enabled", en, (int)sizeof(en));
            if (!name[0]) get_param(body, "server_name", name, (int)sizeof(name));
            if (!uri[0]) get_param(body, "uri_field", uri, (int)sizeof(uri));
            if (!port[0]) get_param(body, "server_port", port, (int)sizeof(port));
        }
        if (seq(en, "0") != 0 && seq(en, "1") != 0) { send_err(cfd, "invalid_enabled"); sys_close(cfd); return; }
        if (mode == REMOTE_MODE_QRZL) {
            struct qrzl_set qs;
            char protocol[24], htype[40], hpath[256], ival[16], hcs[256];
            char mtype[24], msrv[160], muser[160], mpass[160], vip[80], vport[16];
            char asw[16], dis[16], bsw[16], ldown[16], lup[16], ourl[256];
            int has[17];
            long vp;
            memset(has, 0, sizeof(has));
#define QGET(i, nm, buf) do { \
        (buf)[0] = 0; \
        if (query && get_param(query, nm, (buf), (int)sizeof(buf)) == 0) has[i] = 1; \
        else if (body && get_param(body, nm, (buf), (int)sizeof(buf)) == 0) has[i] = 1; \
    } while (0)
            QGET(0, "protocol_type", protocol);
            QGET(1, "http_request_type", htype);
            QGET(2, "http_path", hpath);
            QGET(3, "request_interval", ival);
            QGET(4, "http_cs_result_path", hcs);
            QGET(5, "mqtt_type", mtype);
            QGET(6, "mqtt_server", msrv);
            QGET(7, "mqtt_username", muser);
            QGET(8, "mqtt_password", mpass);
            QGET(9, "vsim_cloud_ip", vip);
            QGET(10, "vsim_cloud_port", vport);
            QGET(11, "authentic_switch", asw);
            QGET(12, "user_net_disconnect", dis);
            QGET(13, "lte_band_auto_switch", bsw);
            QGET(14, "limit_down_speed", ldown);
            QGET(15, "limit_up_speed", lup);
            QGET(16, "ota_check_url", ourl);
#undef QGET
            if (has[0] && !qrzl_enum_ok(protocol, QRZL_PROTO_TYPES) &&
                !qrzl_same_cur("qrzl_cloud_protocol_type", protocol)) { send_err(cfd, "invalid_protocol_type"); sys_close(cfd); return; }
            if (has[1] && !qrzl_enum_ok(htype, QRZL_HTTP_TYPES) && !qrzl_same_cur("qrzl_cloud_http_request_type", htype)) { send_err(cfd, "invalid_http_request_type"); sys_close(cfd); return; }
            if (has[2] && !qrzl_ident_ok(hpath, 255, 1)) { send_err(cfd, "invalid_http_path"); sys_close(cfd); return; }
            if (has[3] && ival[0] && !digits_only(ival, 1, 9)) { send_err(cfd, "invalid_request_interval"); sys_close(cfd); return; }
            if (has[4] && !qrzl_ident_ok(hcs, 255, 1)) { send_err(cfd, "invalid_http_cs_result_path"); sys_close(cfd); return; }
            if (has[5] && !qrzl_enum_ok(mtype, QRZL_MQTT_TYPES) && !qrzl_same_cur("qrzl_cloud_mqtt_type", mtype)) { send_err(cfd, "invalid_mqtt_type"); sys_close(cfd); return; }
            if (has[6] && !qrzl_ident_ok(msrv, 127, 1)) { send_err(cfd, "invalid_mqtt_server"); sys_close(cfd); return; }
            if (has[7] && !qrzl_ident_ok(muser, 127, 1)) { send_err(cfd, "invalid_mqtt_username"); sys_close(cfd); return; }
            if (has[8] && !qrzl_ident_ok(mpass, 127, 1)) { send_err(cfd, "invalid_mqtt_password"); sys_close(cfd); return; }
            if (has[9] && !qrzl_ident_ok(vip, 63, 1)) { send_err(cfd, "invalid_vsim_ip"); sys_close(cfd); return; }
            if (has[10] && vport[0]) {
                if (!digits_only(vport, 1, 5)) { send_err(cfd, "invalid_port"); sys_close(cfd); return; }
                vp = parse_dec(vport);
                if (vp < 1 || vp > 65535) { send_err(cfd, "invalid_port"); sys_close(cfd); return; }
            }
            if (has[11] && seq(asw, "0") != 0 && seq(asw, "1") != 0 && !qrzl_same_cur("qrzl_cloud_authentic_switch", asw)) { send_err(cfd, "invalid_switch"); sys_close(cfd); return; }
            if (has[12] && seq(dis, "0") != 0 && seq(dis, "1") != 0 && !qrzl_same_cur("qrzl_user_net_disconn", dis)) { send_err(cfd, "invalid_switch"); sys_close(cfd); return; }
            if (has[13] && seq(bsw, "0") != 0 && seq(bsw, "1") != 0 && !qrzl_same_cur("qrzl_lte_band_auto_switch", bsw)) { send_err(cfd, "invalid_switch"); sys_close(cfd); return; }
            if (has[14] && ldown[0] && !digits_only(ldown, 1, 9)) { send_err(cfd, "invalid_speed"); sys_close(cfd); return; }
            if (has[15] && lup[0] && !digits_only(lup, 1, 9)) { send_err(cfd, "invalid_speed"); sys_close(cfd); return; }
            if (has[16] && !qrzl_ident_ok(ourl, 255, 1)) { send_err(cfd, "invalid_ota_url"); sys_close(cfd); return; }
            memset(&qs, 0, sizeof(qs));
            qs.enabled = en;
            if (has[0]) qs.protocol_type = protocol;
            if (has[1]) qs.http_request_type = htype;
            if (has[2]) qs.http_path = hpath;
            if (has[3]) qs.request_interval = ival;
            if (has[4]) qs.http_cs_result_path = hcs;
            if (has[5]) qs.mqtt_type = mtype;
            if (has[6]) qs.mqtt_server = msrv;
            if (has[7]) qs.mqtt_username = muser;
            if (has[8]) qs.mqtt_password = mpass;
            if (has[9]) qs.vsim_cloud_ip = vip;
            if (has[10]) qs.vsim_cloud_port = vport;
            if (has[11]) qs.authentic_switch = asw;
            if (has[12]) qs.user_net_disconnect = dis;
            if (has[13]) qs.lte_band_auto_switch = bsw;
            if (has[14]) qs.limit_down_speed = ldown;
            if (has[15]) qs.limit_up_speed = lup;
            if (has[16]) qs.ota_check_url = ourl;
            if (remote_qrzl_set(&qs) != 0) { send_err(cfd, "write_failed"); sys_close(cfd); return; }
            logmsg("[z39webd] remote qrzl set ok\n");
            send_json(cfd, 200, "{\"result\":\"success\"}");
            sys_close(cfd); return;
        }
        if (mode == REMOTE_MODE_ALK) {
            struct alk_set as;
            char host[72], port[16], tport[16], paths[9][72];
            int has[12];
            int i;
            long vp;
            memset(has, 0, sizeof(has));
            memset(paths, 0, sizeof(paths));
#define ALKGET(idx, buf, nm) do { \
        (buf)[0] = 0; \
        if (query && get_param(query, nm, (buf), (int)sizeof(buf)) == 0) has[idx] = 1; \
        else if (body && get_param(body, nm, (buf), (int)sizeof(buf)) == 0) has[idx] = 1; \
    } while (0)
            ALKGET(0, host, "serverhost");
            ALKGET(1, port, "serverport");
            ALKGET(2, tport, "servertport");
            for (i = 0; i < 9; i++) {
                char nm[16];
                char *p = nm;
                const char *base = "serverpath";
                while (*base) *p++ = *base++;
                *p++ = (char)('1' + i);
                *p = 0;
                ALKGET(3 + i, paths[i], nm);
            }
#undef ALKGET
            if (has[0] && !alk_host_ok(host)) { send_err(cfd, "invalid_server_host"); sys_close(cfd); return; }
            if (has[1] && port[0]) {
                if (!digits_only(port, 1, 5)) { send_err(cfd, "invalid_port"); sys_close(cfd); return; }
                vp = parse_dec(port);
                if (vp < 1 || vp > 65535) { send_err(cfd, "invalid_port"); sys_close(cfd); return; }
            }
            if (has[2] && tport[0]) {
                if (!digits_only(tport, 1, 5)) { send_err(cfd, "invalid_port"); sys_close(cfd); return; }
                vp = parse_dec(tport);
                if (vp < 1 || vp > 65535) { send_err(cfd, "invalid_port"); sys_close(cfd); return; }
            }
            for (i = 0; i < 9; i++) {
                if (has[3 + i] && !alk_path_ok(paths[i])) { send_err(cfd, "invalid_server_path"); sys_close(cfd); return; }
            }
            memset(&as, 0, sizeof(as));
            as.enabled = en;
            if (has[0]) as.serverhost = host;
            if (has[1]) as.serverport = port;
            if (has[2]) as.servertport = tport;
            for (i = 0; i < 9; i++) { if (has[3 + i]) as.serverpath[i] = paths[i]; }
            if (remote_alk_set(&as) != 0) { send_err(cfd, "write_failed"); sys_close(cfd); return; }
            logmsg("[z39webd] remote alk set ok\n");
            send_json(cfd, 200, "{\"result\":\"success\"}");
            sys_close(cfd); return;
        }
        if (mode == REMOTE_MODE_REMO) {
            /* REMO allows empty host / path / port (written as empty to NV);
             * zte_ufi falls back or fails DM init itself when they are empty */
            if (!lp_text_valid(name, 127, 1) || sfind(name, " ") >= 0) { send_err(cfd, "invalid_server_name"); sys_close(cfd); return; }
            if (!lp_text_valid(uri, 127, 1) || sfind(uri, " ") >= 0) { send_err(cfd, "invalid_uri"); sys_close(cfd); return; }
        } else {
            if (!lp_text_valid(name, 128, 0) || sfind(name, " ") >= 0) { send_err(cfd, "invalid_server_name"); sys_close(cfd); return; }
            if (!lp_text_valid(uri, 160, 0) || sfind(uri, " ") >= 0) { send_err(cfd, "invalid_uri"); sys_close(cfd); return; }
        }
        if (mode == REMOTE_MODE_REMO && !port[0]) {
            /* REMO allows an empty port (kept empty in NV, e.g. while disabling DM) */
        } else {
            if (!digits_only(port, 1, 5)) { send_err(cfd, "invalid_port"); sys_close(cfd); return; }
            pv = parse_dec(port);
            if (pv < 1 || pv > 65535) { send_err(cfd, "invalid_port"); sys_close(cfd); return; }
        }
        if (mode == REMOTE_MODE_REMO) {
            if (remote_remo_set(en, name, uri, port) != 0) { send_err(cfd, "write_failed"); sys_close(cfd); return; }
            logmsg("[z39webd] remote remo set ok\n");
            send_json(cfd, 200, "{\"result\":\"success\"}");
            sys_close(cfd); return;
        }
        if (remote_set_all(en, name, uri, port) != 0) { send_err(cfd, "write_failed"); sys_close(cfd); return; }
        was = remote_probe(psline, (int)sizeof(psline), &tpid);
        if (seq(en, "0") == 0) {
            if (was && tm_stop(psline, (int)sizeof(psline), &tpid)) {
                logmsg("[z39webd] remote tm stopped\n");
            } else if (!was) {
                sys_unlink("/tmp/terminal_mgmt.time");
            }
        } else {
            if (was) tm_stop(psline, (int)sizeof(psline), &tpid);
            if (tm_start() != 0) { send_err(cfd, "write_failed"); sys_close(cfd); return; }
            logmsg("[z39webd] remote tm started\n");
        }
        logmsg("[z39webd] remote set ok\n");
        send_json(cfd, 200, "{\"result\":\"success\"}");
        sys_close(cfd); return;
    }

    if (seq(method, "GET") == 0 && seq(path, "/remote/mqtt/status") == 0) {
        static char mlog[4097];
        static char mjson[32768];
        char *jp = mjson;
        char host[256], port[16], user[128], pass[256], report[16], tfirst[160], tloop[160], psline[256];
        int pid = 0, running = 0, avail = 0, enabled_bool = 0, mode;
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        mode = remote_mode();
        if (mode == REMOTE_MODE_NONE) { send_err(cfd, "not_supported"); sys_close(cfd); return; }
        if (mode == REMOTE_MODE_REMO) avail = remote_mqtt_available();
        if (!avail) {
            send_json(cfd, 200, "{\"result\":\"success\",\"available\":false}");
            sys_close(cfd); return;
        }
        host[0] = port[0] = user[0] = pass[0] = report[0] = tfirst[0] = tloop[0] = psline[0] = 0;
        nv_get("remo_mqtt_request_host", host, (int)sizeof(host));
        nv_get("remo_mqtt_request_port", port, (int)sizeof(port));
        nv_get("remo_mqtt_request_username", user, (int)sizeof(user));
        nv_get("remo_mqtt_request_password", pass, (int)sizeof(pass));
        nv_get("remo_mqtt_report_time", report, (int)sizeof(report));
        nv_get("remo_mqtt_table_first", tfirst, (int)sizeof(tfirst));
        nv_get("remo_mqtt_table_loop", tloop, (int)sizeof(tloop));
        enabled_bool = remote_mqtt_enabled();
        running = remote_mqtt_running(&pid, psline, (int)sizeof(psline));
        mlog[0] = 0;
        remote_mqtt_proc_log(mlog, (int)sizeof(mlog));
        jp = append(jp, "{\"result\":\"success\",\"available\":true,\"enabled\":");
        jp = append(jp, enabled_bool ? "true" : "false");
        jp = append(jp, ",\"client\":\"");
        jp = append_json_esc(jp, remote_mqtt_client_path());
        jp = append(jp, "\",\"state\":\"");
        jp = append(jp, running ? "running" : "stopped");
        jp = append(jp, "\",\"pid\":");
        jp = append_int(jp, running ? pid : 0);
        jp = append(jp, ",\"ps\":\"");
        jp = append_json_esc(jp, running ? psline : "");
        jp = append(jp, "\",\"host\":\"");
        jp = append_json_esc(jp, host);
        jp = append(jp, "\",\"port\":\"");
        jp = append_json_esc(jp, port);
        jp = append(jp, "\",\"username\":\"");
        jp = append_json_esc(jp, user);
        jp = append(jp, "\",\"password\":\"");
        jp = append_json_esc(jp, pass);
        jp = append(jp, "\",\"report_time\":\"");
        jp = append_json_esc(jp, report);
        jp = append(jp, "\",\"table_first\":\"");
        jp = append_json_esc(jp, tfirst);
        jp = append(jp, "\",\"table_loop\":\"");
        jp = append_json_esc(jp, tloop);
        jp = append(jp, "\",\"log\":\"");
        jp = append_json_esc(jp, mlog);
        jp = append(jp, "\"}");
        *jp = 0;
        send_json(cfd, 200, mjson);
        sys_close(cfd); return;
    }

    if (seq(method, "POST") == 0 && seq(path, "/remote/mqtt/set") == 0) {
        char en[8], host[128], port[16], user[128], pass[300], report[24], tfirst[200], tloop[200];
        long pv;
        int mode;
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        mode = remote_mode();
        if (mode == REMOTE_MODE_NONE) { send_err(cfd, "not_supported"); sys_close(cfd); return; }
        if (mode != REMOTE_MODE_REMO || !remote_mqtt_available()) { send_err(cfd, "not_supported"); sys_close(cfd); return; }
        en[0] = host[0] = port[0] = user[0] = pass[0] = report[0] = tfirst[0] = tloop[0] = 0;
        if (query) {
            get_param(query, "enabled", en, (int)sizeof(en));
            get_param(query, "server_name", host, (int)sizeof(host));
            get_param(query, "server_port", port, (int)sizeof(port));
            get_param(query, "username", user, (int)sizeof(user));
            get_param(query, "password", pass, (int)sizeof(pass));
            get_param(query, "report_time", report, (int)sizeof(report));
            get_param(query, "table_first", tfirst, (int)sizeof(tfirst));
            get_param(query, "table_loop", tloop, (int)sizeof(tloop));
        }
        if (body) {
            if (!en[0]) get_param(body, "enabled", en, (int)sizeof(en));
            if (!host[0]) get_param(body, "server_name", host, (int)sizeof(host));
            if (!port[0]) get_param(body, "server_port", port, (int)sizeof(port));
            if (!user[0]) get_param(body, "username", user, (int)sizeof(user));
            if (!pass[0]) get_param(body, "password", pass, (int)sizeof(pass));
            if (!report[0]) get_param(body, "report_time", report, (int)sizeof(report));
            if (!tfirst[0]) get_param(body, "table_first", tfirst, (int)sizeof(tfirst));
            if (!tloop[0]) get_param(body, "table_loop", tloop, (int)sizeof(tloop));
        }
        if (seq(en, "0") != 0 && seq(en, "1") != 0) { send_err(cfd, "invalid_enabled"); sys_close(cfd); return; }
        if (!mqtt_ident_valid(host, 63)) { send_err(cfd, "invalid_server_name"); sys_close(cfd); return; }
        if (!digits_only(port, 1, 5)) { send_err(cfd, "invalid_port"); sys_close(cfd); return; }
        pv = parse_dec(port);
        if (pv < 1 || pv > 65535) { send_err(cfd, "invalid_port"); sys_close(cfd); return; }
        if (!mqtt_ident_valid(user, 63)) { send_err(cfd, "invalid_username"); sys_close(cfd); return; }
        if (!mqtt_ident_valid(pass, 255)) { send_err(cfd, "invalid_password"); sys_close(cfd); return; }
        if (!mqtt_report_valid(report)) { send_err(cfd, "invalid_report_time"); sys_close(cfd); return; }
        if (!mqtt_table_valid(tfirst) || !mqtt_table_valid(tloop)) { send_err(cfd, "invalid_table"); sys_close(cfd); return; }
        if (remote_mqtt_set(en, host, port, user, pass, report, tfirst, tloop) != 0) {
            send_err(cfd, "write_failed"); sys_close(cfd); return;
        }
        logmsg("[z39webd] remote mqtt set ok\n");
        send_json(cfd, 200, "{\"result\":\"success\"}");
        sys_close(cfd); return;
    }

    if (seq(method, "GET") == 0 && seq(path, "/remote/auth/status") == 0) {
        static char alog[4097];
        static char ajson[32768];
        char *jp = ajson;
        char host[160], apath[200], white[1024], psline[256], wkey[48], slot[16], local[8];
        int pid = 0, running = 0, avail = 0, enabled_bool = 0, mode;
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        mode = remote_mode();
        if (mode == REMOTE_MODE_NONE) { send_err(cfd, "not_supported"); sys_close(cfd); return; }
        if (mode == REMOTE_MODE_REMO) avail = remote_auth_available();
        if (!avail) {
            send_json(cfd, 200, "{\"result\":\"success\",\"available\":false}");
            sys_close(cfd); return;
        }
        host[0] = apath[0] = white[0] = psline[0] = local[0] = 0;
        remote_auth_slot(slot, (int)sizeof(slot));
        remote_auth_whitelist_key(wkey, (int)sizeof(wkey));
        nv_get("auth_custom_host", host, (int)sizeof(host));
        nv_get("auth_custom_path", apath, (int)sizeof(apath));
        nv_get(wkey, white, (int)sizeof(white));
        nv_get("auth_local_switch", local, (int)sizeof(local));
        enabled_bool = remote_auth_enabled();
        running = remote_auth_running(&pid, psline, (int)sizeof(psline));
        alog[0] = 0;
        remote_auth_proc_log(alog, (int)sizeof(alog));
        jp = append(jp, "{\"result\":\"success\",\"available\":true,\"enabled\":");
        jp = append(jp, enabled_bool ? "true" : "false");
        jp = append(jp, ",\"client\":\"");
        jp = append_json_esc(jp, remote_auth_client_path());
        jp = append(jp, "\",\"state\":\"");
        jp = append(jp, running ? "running" : "stopped");
        jp = append(jp, "\",\"pid\":");
        jp = append_int(jp, running ? pid : 0);
        jp = append(jp, ",\"ps\":\"");
        jp = append_json_esc(jp, running ? psline : "");
        jp = append(jp, "\",\"host\":\"");
        jp = append_json_esc(jp, host);
        jp = append(jp, "\",\"path\":\"");
        jp = append_json_esc(jp, apath);
        jp = append(jp, "\",\"whitelist\":\"");
        jp = append_json_esc(jp, white);
        jp = append(jp, "\",\"whitelist_key\":\"");
        jp = append_json_esc(jp, wkey);
        jp = append(jp, "\",\"slot\":\"");
        jp = append_json_esc(jp, slot);
        jp = append(jp, "\",\"local_switch\":\"");
        jp = append_json_esc(jp, local);
        jp = append(jp, "\",\"log\":\"");
        jp = append_json_esc(jp, alog);
        jp = append(jp, "\"}");
        *jp = 0;
        send_json(cfd, 200, ajson);
        sys_close(cfd); return;
    }

    if (seq(method, "POST") == 0 && seq(path, "/remote/auth/set") == 0) {
        char en[8], host[160], apath[200], white[1024];
        int mode;
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        mode = remote_mode();
        if (mode == REMOTE_MODE_NONE) { send_err(cfd, "not_supported"); sys_close(cfd); return; }
        if (mode != REMOTE_MODE_REMO || !remote_auth_available()) { send_err(cfd, "not_supported"); sys_close(cfd); return; }
        en[0] = host[0] = apath[0] = white[0] = 0;
        if (query) {
            get_param(query, "enabled", en, (int)sizeof(en));
            get_param(query, "server_name", host, (int)sizeof(host));
            get_param(query, "uri_field", apath, (int)sizeof(apath));
            get_param(query, "whitelist", white, (int)sizeof(white));
        }
        if (body) {
            if (!en[0]) get_param(body, "enabled", en, (int)sizeof(en));
            if (!host[0]) get_param(body, "server_name", host, (int)sizeof(host));
            if (!apath[0]) get_param(body, "uri_field", apath, (int)sizeof(apath));
            if (!white[0]) get_param(body, "whitelist", white, (int)sizeof(white));
        }
        if (seq(en, "0") != 0 && seq(en, "1") != 0) { send_err(cfd, "invalid_enabled"); sys_close(cfd); return; }
        if (!mqtt_ident_valid(host, 127) || sfind(host, "/") >= 0) { send_err(cfd, "invalid_server_name"); sys_close(cfd); return; }
        if (!mqtt_ident_valid(apath, 127) || apath[0] != '/') { send_err(cfd, "invalid_uri"); sys_close(cfd); return; }
        if (!auth_whitelist_valid(white)) { send_err(cfd, "invalid_whitelist"); sys_close(cfd); return; }
        if (remote_auth_set(en, host, apath, white) != 0) {
            send_err(cfd, "write_failed"); sys_close(cfd); return;
        }
        logmsg("[z39webd] remote auth set ok\n");
        send_json(cfd, 200, "{\"result\":\"success\"}");
        sys_close(cfd); return;
    }

    if (seq(method, "GET") == 0 && seq(path, "/fota/status") == 0) {
        static char flog[4097];
        static char fjson[32768];
        char *jp = fjson;
        char host[256], port[16], auto_update[16], interval_day[16], roaming[16];
        char cur_state[64], new_state[64], version[160], psline[256];
        int pid = 0, running = 0, avail = 0, mode;
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        mode = remote_mode();
        if (mode == REMOTE_MODE_NONE) { send_err(cfd, "not_supported"); sys_close(cfd); return; }
        if (mode == REMOTE_MODE_REMO) avail = remote_fota_available();
        if (!avail) {
            send_json(cfd, 200, "{\"result\":\"success\",\"available\":false}");
            sys_close(cfd); return;
        }
        host[0] = port[0] = auto_update[0] = interval_day[0] = roaming[0] = 0;
        cur_state[0] = new_state[0] = version[0] = psline[0] = 0;
        nv_get("fota_request_host", host, (int)sizeof(host));
        nv_get("fota_request_port", port, (int)sizeof(port));
        nv_get("fota_updateMode", auto_update, (int)sizeof(auto_update));
        nv_get("fota_updateIntervalDay", interval_day, (int)sizeof(interval_day));
        nv_get("fota_allowRoamingUpdate", roaming, (int)sizeof(roaming));
        nv_get("fota_current_upgrade_state", cur_state, (int)sizeof(cur_state));
        nv_get("fota_new_version_state", new_state, (int)sizeof(new_state));
        nv_get("cr_inner_version", version, (int)sizeof(version));
        running = remote_fota_running(&pid, psline, (int)sizeof(psline));
        flog[0] = 0;
        remote_fota_proc_log(flog, (int)sizeof(flog));
        jp = append(jp, "{\"result\":\"success\",\"available\":true,\"client\":\"");
        jp = append_json_esc(jp, remote_fota_client_path());
        jp = append(jp, "\",\"state\":\"");
        jp = append(jp, running ? "running" : "stopped");
        jp = append(jp, "\",\"pid\":");
        jp = append_int(jp, running ? pid : 0);
        jp = append(jp, ",\"ps\":\"");
        jp = append_json_esc(jp, running ? psline : "");
        jp = append(jp, "\",\"host\":\"");
        jp = append_json_esc(jp, host);
        jp = append(jp, "\",\"port\":\"");
        jp = append_json_esc(jp, port);
        jp = append(jp, "\",\"auto_update\":\"");
        jp = append_json_esc(jp, auto_update);
        jp = append(jp, "\",\"interval_day\":\"");
        jp = append_json_esc(jp, interval_day);
        jp = append(jp, "\",\"allow_roaming\":\"");
        jp = append_json_esc(jp, roaming);
        jp = append(jp, "\",\"current_state\":\"");
        jp = append_json_esc(jp, cur_state);
        jp = append(jp, "\",\"new_version_state\":\"");
        jp = append_json_esc(jp, new_state);
        jp = append(jp, "\",\"version\":\"");
        jp = append_json_esc(jp, version);
        jp = append(jp, "\",\"log\":\"");
        jp = append_json_esc(jp, flog);
        jp = append(jp, "\"}");
        *jp = 0;
        send_json(cfd, 200, fjson);
        sys_close(cfd); return;
    }

    if (seq(method, "POST") == 0 && seq(path, "/fota/set") == 0) {
        char host[160], port[16], auto_update[8], interval_day[16], roaming[8];
        long pv, iv;
        int mode;
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        mode = remote_mode();
        if (mode == REMOTE_MODE_NONE) { send_err(cfd, "not_supported"); sys_close(cfd); return; }
        if (mode != REMOTE_MODE_REMO || !remote_fota_available()) { send_err(cfd, "not_supported"); sys_close(cfd); return; }
        host[0] = port[0] = auto_update[0] = interval_day[0] = roaming[0] = 0;
        if (query) {
            get_param(query, "server_name", host, (int)sizeof(host));
            get_param(query, "server_port", port, (int)sizeof(port));
            get_param(query, "auto_update", auto_update, (int)sizeof(auto_update));
            get_param(query, "interval_day", interval_day, (int)sizeof(interval_day));
            get_param(query, "allow_roaming", roaming, (int)sizeof(roaming));
        }
        if (body) {
            if (!host[0]) get_param(body, "server_name", host, (int)sizeof(host));
            if (!port[0]) get_param(body, "server_port", port, (int)sizeof(port));
            if (!auto_update[0]) get_param(body, "auto_update", auto_update, (int)sizeof(auto_update));
            if (!interval_day[0]) get_param(body, "interval_day", interval_day, (int)sizeof(interval_day));
            if (!roaming[0]) get_param(body, "allow_roaming", roaming, (int)sizeof(roaming));
        }
        if (!mqtt_ident_valid(host, 127) || sfind(host, "/") >= 0) { send_err(cfd, "invalid_server_name"); sys_close(cfd); return; }
        if (!digits_only(port, 1, 5)) { send_err(cfd, "invalid_port"); sys_close(cfd); return; }
        pv = parse_dec(port);
        if (pv < 1 || pv > 65535) { send_err(cfd, "invalid_port"); sys_close(cfd); return; }
        if (seq(auto_update, "0") != 0 && seq(auto_update, "1") != 0) { send_err(cfd, "invalid_auto_update"); sys_close(cfd); return; }
        if (!digits_only(interval_day, 1, 3)) { send_err(cfd, "invalid_interval_day"); sys_close(cfd); return; }
        iv = parse_dec(interval_day);
        if (iv < 1 || iv > 365) { send_err(cfd, "invalid_interval_day"); sys_close(cfd); return; }
        if (seq(roaming, "0") != 0 && seq(roaming, "1") != 0) { send_err(cfd, "invalid_allow_roaming"); sys_close(cfd); return; }
        if (remote_fota_set(host, port, auto_update, interval_day, roaming) != 0) {
            send_err(cfd, "write_failed"); sys_close(cfd); return;
        }
        logmsg("[z39webd] remote fota set ok\n");
        send_json(cfd, 200, "{\"result\":\"success\"}");
        sys_close(cfd); return;
    }

    if (seq(method, "GET") == 0 && seq(path, "/ttl/status") == 0) {
        int ttl = 0;
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        if (ttl_read(&ttl) != 0) { send_err(cfd, "not_supported"); sys_close(cfd); return; }
        {
            char json[64], *jp = json;
            jp = append(jp, "{\"result\":\"success\",\"ttl\":");
            jp = append_int(jp, ttl);
            jp = append(jp, "}");
            *jp = 0;
            send_json(cfd, 200, json);
        }
        sys_close(cfd); return;
    }

    if (seq(method, "POST") == 0 && seq(path, "/ttl/set") == 0) {
        char val[16];
        long v;
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        val[0] = 0;
        if (query) get_param(query, "ttl", val, (int)sizeof(val));
        if (!val[0] && body) get_param(body, "ttl", val, (int)sizeof(val));
        trim_eol(val);
        if (!digits_only(val, 1, 3)) { send_err(cfd, "invalid_ttl"); sys_close(cfd); return; }
        v = parse_dec(val);
        if (v < 1 || v > 255) { send_err(cfd, "invalid_ttl"); sys_close(cfd); return; }
        if (ttl_apply((int)v) != 0) { send_err(cfd, "write_failed"); sys_close(cfd); return; }
        logmsg("[z39webd] ttl set ok\n");
        {
            char json[64], *jp = json;
            jp = append(jp, "{\"result\":\"success\",\"ttl\":");
            jp = append_int(jp, (int)v);
            jp = append(jp, "}");
            *jp = 0;
            send_json(cfd, 200, json);
        }
        sys_close(cfd); return;
    }

    if (seq(method, "GET") == 0 && seq(path, "/adbd/status") == 0) {
        char svc[32], pers[32], json[256], *jp = json;
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        adbd_wireless_read(svc, (int)sizeof(svc), pers, (int)sizeof(pers));
        jp = append(jp, "{\"result\":\"success\",");
        jp = adbd_status_json(jp, proc_running("adbd") ? 1 : 0, svc, pers);
        jp = append(jp, "}");
        *jp = 0;
        send_json(cfd, 200, json);
        sys_close(cfd); return;
    }

    if (seq(method, "POST") == 0 && seq(path, "/adbd/set") == 0) {
        char ab[8], tb[8], pb[16];
        char svc[32], pers[32], newval[16];
        int running, want_adbd, tcp_given = 0, tcp_on = 0, pv = 0, nv_changed = 0, changed = 0, i;
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        ab[0] = tb[0] = pb[0] = 0;
        if (query) {
            get_param(query, "adbd", ab, (int)sizeof(ab));
            get_param(query, "tcp", tb, (int)sizeof(tb));
            get_param(query, "port", pb, (int)sizeof(pb));
        }
        if (body) {
            if (!ab[0]) get_param(body, "adbd", ab, (int)sizeof(ab));
            if (!tb[0]) get_param(body, "tcp", tb, (int)sizeof(tb));
            if (!pb[0]) get_param(body, "port", pb, (int)sizeof(pb));
        }
        running = proc_running("adbd") ? 1 : 0;
        if (ab[0]) {
            if (seq(ab, "0") == 0) want_adbd = 0;
            else if (seq(ab, "1") == 0) want_adbd = 1;
            else { send_err(cfd, "invalid_adbd"); sys_close(cfd); return; }
        } else {
            want_adbd = running;
        }
        if (tb[0]) {
            if (seq(tb, "0") == 0) { tcp_given = 1; tcp_on = 0; }
            else if (seq(tb, "1") == 0) { tcp_given = 1; tcp_on = 1; }
            else { send_err(cfd, "invalid_tcp"); sys_close(cfd); return; }
        }
        newval[0] = 0;
        if (tcp_on) {
            char *np = newval;
            if (!digits_only(pb, 1, 5)) { send_err(cfd, "invalid_port"); sys_close(cfd); return; }
            pv = (int)parse_dec(pb);
            if (pv < 1 || pv > 65535) { send_err(cfd, "invalid_port"); sys_close(cfd); return; }
            np = append_int(np, pv);
            *np = 0;
        }
        adbd_wireless_read(svc, (int)sizeof(svc), pers, (int)sizeof(pers));
        if (tcp_given) nv_changed = (seq(svc, newval) != 0 || seq(pers, newval) != 0) ? 1 : 0;
        changed = (nv_changed || want_adbd != running) ? 1 : 0;
        if (changed) {
            if (nv_changed) {
                if (adbd_wireless_set(tcp_on, pv) != 0) { send_err(cfd, "write_failed"); sys_close(cfd); return; }
            }
            adbd_restart(want_adbd);
            for (i = 0; i < 15; i++) {
                int r = proc_running("adbd") ? 1 : 0;
                if (r == want_adbd) break;
                sys_sleep_ms(100);
            }
            adbd_wireless_read(svc, (int)sizeof(svc), pers, (int)sizeof(pers));
            logmsg(want_adbd ? "[z39webd] adbd restarted\n" : "[z39webd] adbd stopped\n");
        }
        {
            char json[320], *jp = json;
            jp = append(jp, "{\"result\":\"success\",\"changed\":");
            jp = append(jp, changed ? "true" : "false");
            jp = append(jp, ",");
            jp = adbd_status_json(jp, proc_running("adbd") ? 1 : 0, svc, pers);
            jp = append(jp, "}");
            *jp = 0;
            send_json(cfd, 200, json);
        }
        sys_close(cfd); return;
    }

    if (seq(method, "GET") == 0 && seq(path, "/baseband/status") == 0) {
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        {
            char sn[32], imei[32], wifi_mac[16], lan_mac[16];
            char json[320], *p = json;
            if (read_sn(sn, sizeof(sn)) < 0) sn[0] = 0;
            if (read_imei(imei, sizeof(imei)) < 0) imei[0] = 0;
            if (read_mac(0, wifi_mac, sizeof(wifi_mac)) < 0) wifi_mac[0] = 0;
            if (read_mac(1, lan_mac, sizeof(lan_mac)) < 0) lan_mac[0] = 0;
            p = append(p, "{\"result\":\"success\",\"sn\":\"");
            p = append(p, sn);
            p = append(p, "\",\"imei\":\"");
            p = append(p, imei);
            p = append(p, "\",\"wifi_mac\":\"");
            p = append(p, wifi_mac);
            p = append(p, "\",\"lan_mac\":\"");
            p = append(p, lan_mac);
            p = append(p, "\"}");
            *p = 0;
            send_json(cfd, 200, json);
        }
        sys_close(cfd); return;
    }

    if (seq(method, "GET") == 0 && seq(path, "/band/status") == 0) {
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        {
            char support[256], locked[256], reside[64];
            char json[640], *p = json;
            support[0] = 0; locked[0] = 0; reside[0] = 0;
            if (read_band_all(support, (int)sizeof(support), locked, (int)sizeof(locked), reside, (int)sizeof(reside)) < 0) {
                send_err(cfd, "read_failed");
                sys_close(cfd); return;
            }
            p = append(p, "{\"result\":\"success\",\"support\":\"");
            p = append(p, support);
            p = append(p, "\",\"locked\":\"");
            p = append(p, locked);
            p = append(p, "\",\"reside\":\"");
            p = append(p, reside);
            p = append(p, "\"}");
            *p = 0;
            send_json(cfd, 200, json);
        }
        sys_close(cfd); return;
    }

    if (seq(method, "POST") == 0 && seq(path, "/band/set_lock") == 0) {
        char val[512];
        int w[9];
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        val[0] = 0;
        if (query) get_param(query, "band_list", val, (int)sizeof(val));
        if (!val[0]) get_param(body, "band_list", val, (int)sizeof(val));
        if (parse_band_list(val, w, 9) < 0) { send_err(cfd, "invalid_band_list"); sys_close(cfd); return; }
        if (write_band_lock(w, 9) == 0) {
            logmsg("[z39webd] set_lock_band ok\n");
            send_json(cfd, 200, "{\"result\":\"success\"}");
        } else {
            logmsg("[z39webd] set_lock_band failed\n");
            send_err(cfd, "write_failed");
        }
        sys_close(cfd); return;
    }

    if (seq(method, "GET") == 0 && seq(path, "/cell/status") == 0) {
        char cpin[32], lc_state[16], lock_set[32], band[16], arfcn[16], pci[16], nettype[16], ci[16];
        char json[384], *p = json;
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        read_cell_status(cpin, (int)sizeof(cpin), lc_state, (int)sizeof(lc_state),
                         lock_set, (int)sizeof(lock_set), band, (int)sizeof(band),
                         arfcn, (int)sizeof(arfcn), pci, (int)sizeof(pci), nettype, (int)sizeof(nettype),
                         ci, (int)sizeof(ci));
        p = append(p, "{\"result\":\"success\",\"band\":\"");
        p = append(p, band);
        p = append(p, "\",\"arfcn\":\"");
        p = append(p, arfcn);
        p = append(p, "\",\"pci\":\"");
        p = append(p, pci);
        p = append(p, "\",\"ci\":\"");
        p = append(p, ci);
        p = append(p, "\",\"cell_lock_set\":\"");
        p = append(p, lock_set);
        p = append(p, "\",\"cell_lock_state\":\"");
        p = append(p, lc_state);
        p = append(p, "\",\"network_type\":\"");
        p = append(p, nettype);
        p = append(p, "\",\"cpin\":\"");
        p = append(p, cpin);
        p = append(p, "\"}");
        *p = 0;
        send_json(cfd, 200, json);
        sys_close(cfd); return;
    }

    if (seq(method, "GET") == 0 && seq(path, "/cell/neighbors") == 0) {
        char fv[16];
        int force = 0, n;
        long now;
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        fv[0] = 0;
        if (query) get_param(query, "force", fv, (int)sizeof(fv));
        if (seq(fv, "1") == 0) force = 1;
        now = sys_time();
        if (force) sys_unlink(NB_CACHE_PATH);
        if (!force) {
            n = read_file_all(NB_CACHE_PATH, g_nb_cache, (int)sizeof(g_nb_cache));
            if (n > 0) {
                send_json(cfd, 200, g_nb_cache);
                sys_close(cfd); return;
            }
        }
        {
            long start_ts = now, elapsed;
            int avg = 0, active;
            char json[160], *jp = json;
            active = nb_scan_active(now, &start_ts);
            if (!active && !force) {
                /* no cache and no scan running: do not auto-trigger, wait for user refresh */
                send_json(cfd, 200, "{\"result\":\"success\",\"cells\":[],\"scanning\":false}");
                sys_close(cfd); return;
            }
            if (!active) {
                nb_start_scan(now, cfd);
                start_ts = now;
            }
            elapsed = now - start_ts;
            if (elapsed < 0) elapsed = 0;
            avg = (int)nb_read_hist();
            jp = append(jp, "{\"result\":\"success\",\"cells\":[],\"scanning\":true,\"elapsed\":");
            jp = append_int(jp, (int)elapsed);
            jp = append(jp, ",\"avg\":");
            jp = append_int(jp, avg);
            jp = append(jp, "}");
            *jp = 0;
            send_json(cfd, 200, json);
        }
        sys_close(cfd); return;
    }

    if (seq(method, "POST") == 0 && seq(path, "/cell/set_lock") == 0) {
        char lc[16], arfcn[16], pci[16];
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        lc[0] = 0; arfcn[0] = 0; pci[0] = 0;
        if (query) {
            get_param(query, "lc", lc, (int)sizeof(lc));
            get_param(query, "arfcn", arfcn, (int)sizeof(arfcn));
            get_param(query, "pci", pci, (int)sizeof(pci));
        }
        if (!lc[0] && body) {
            get_param(body, "lc", lc, (int)sizeof(lc));
            get_param(body, "arfcn", arfcn, (int)sizeof(arfcn));
            get_param(body, "pci", pci, (int)sizeof(pci));
        }
        if (seq(lc, "0") != 0 && seq(lc, "1") != 0) {
            send_err(cfd, "invalid_cell_lock");
            sys_close(cfd); return;
        }
        if (seq(lc, "1") == 0 && (!digits_only(arfcn, 1, 6) || (pci[0] && !digits_only(pci, 1, 3)))) {
            send_err(cfd, "invalid_cell_lock");
            sys_close(cfd); return;
        }
        if (write_cell_control(lc, arfcn, pci) == 0) {
            logmsg("[z39webd] set_lock_cell ok\n");
            send_json(cfd, 200, "{\"result\":\"success\"}");
        } else {
            logmsg("[z39webd] set_lock_cell failed\n");
            send_err(cfd, "write_failed");
        }
        sys_close(cfd); return;
    }

    if (seq(method, "POST") == 0 && (seq(path, "/debug/at") == 0 || seq(path, "/debug/shell") == 0)) {
        static char dbg_cmd[2048];
        int is_at = seq(path, "/debug/at") == 0;
        int trunc = 0, tmo = 0, rc;
        char *dp, *dend, *jp, *q;
        char *argv[4];
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        dbg_cmd[0] = 0;
        if (query) get_param(query, "cmd", dbg_cmd, (int)sizeof(dbg_cmd));
        if (!dbg_cmd[0] && body) get_param(body, "cmd", dbg_cmd, (int)sizeof(dbg_cmd));
        dp = dbg_cmd;
        while (*dp == ' ' || *dp == '\t' || *dp == '\r' || *dp == '\n') dp++;
        if (!*dp) { send_err(cfd, "invalid_cmd"); sys_close(cfd); return; }
        dend = dp + slen(dp);
        while (dend > dp && (dend[-1] == ' ' || dend[-1] == '\t' || dend[-1] == '\r' || dend[-1] == '\n')) dend--;
        *dend = 0;
        if (is_at) {
            if ((dp[0] != 'A' && dp[0] != 'a') || (dp[1] != 'T' && dp[1] != 't')) {
                send_err(cfd, "invalid_at_cmd"); sys_close(cfd); return;
            }
            if ((int)slen(dp) > 60) { send_err(cfd, "cmd_too_long"); sys_close(cfd); return; }
            for (q = dp; *q; q++) {
                if (*q == '\r' || *q == '\n') { send_err(cfd, "invalid_at_cmd"); sys_close(cfd); return; }
            }
            rc = at_request_timed(dp, g_dbg_out, (int)sizeof(g_dbg_out), DBG_AT_TIMEOUT, &trunc, &tmo);
        } else {
            if ((int)slen(dp) > 1024) { send_err(cfd, "cmd_too_long"); sys_close(cfd); return; }
            argv[0] = "/bin/sh"; argv[1] = "-c"; argv[2] = dp; argv[3] = 0;
            rc = run_capture_timed(argv, g_dbg_out, (int)sizeof(g_dbg_out), DBG_SHELL_TIMEOUT, &trunc, &tmo, cfd);
        }
        if (rc < 0 && !(is_at && rc == -2 && tmo)) { send_err(cfd, "exec_failed"); sys_close(cfd); return; }
        if (is_at) clean_at_output(g_dbg_out);
        jp = g_dbg_json;
        jp = append(jp, "{\"result\":\"success\",\"output\":\"");
        jp = append_json_esc(jp, g_dbg_out);
        jp = append(jp, "\",\"timeout\":");
        jp = append(jp, tmo ? "true" : "false");
        jp = append(jp, ",\"truncated\":");
        jp = append(jp, trunc ? "true" : "false");
        jp = append(jp, "}");
        *jp = 0;
        send_json(cfd, 200, g_dbg_json);
        sys_close(cfd); return;
    }

    if (seq(method, "GET") == 0 && (seq(path, "/nic/adb") == 0 || seq(path, "/nic/mode") == 0)) {
        char funcs[128], em[32], json[768], *jp, ser[8], acm[8], nvsel[32];
        int adb_on = 0, adbd_on, mode = 0, net;
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        if (nic_read_mode(&mode, &adb_on, funcs, (int)sizeof(funcs), em, (int)sizeof(em)) < 0) {
            send_err(cfd, "read_failed"); sys_close(cfd); return;
        }
        adbd_on = proc_running("adbd");
        ser[0] = 0; acm[0] = 0;
        read_usb_attr("f_serial/instances_serial", ser, (int)sizeof(ser));
        read_usb_attr("f_acm/instances", acm, (int)sizeof(acm));
        nic_read_select_type(nvsel, (int)sizeof(nvsel));
        net = nic_net_from_funcs(funcs);
        if (net < 0) net = nic_net_from_nv(nvsel);
        jp = json;
        jp = append(jp, "{\"result\":\"success\",\"mode\":");
        jp = append_int(jp, mode);
        jp = append(jp, ",\"mode_name\":\"");
        jp = append(jp, nic_mode_name(mode));
        jp = append(jp, "\",\"adb\":");
        jp = append(jp, adb_on ? "true" : "false");
        jp = append(jp, ",\"adbd\":");
        jp = append(jp, adbd_on ? "true" : "false");
        jp = append(jp, ",\"custom\":");
        jp = append(jp, nic_funcs_is_custom(funcs) ? "true" : "false");
        jp = append(jp, ",\"usb_enum_mode\":\"");
        jp = append_json_esc(jp, em);
        jp = append(jp, "\",\"functions\":\"");
        jp = append_json_esc(jp, funcs);
        jp = append(jp, "\",\"net_type\":\"");
        jp = append(jp, nic_net_name(net));
        jp = append(jp, "\",\"net_nv\":\"");
        jp = append_json_esc(jp, nvsel);
        jp = append(jp, "\",\"serial_num\":\"");
        jp = append_json_esc(jp, ser);
        jp = append(jp, "\",\"acm_num\":\"");
        jp = append_json_esc(jp, acm);
        jp = append(jp, "\"}");
        *jp = 0;
        send_json(cfd, 200, json);
        sys_close(cfd); return;
    }

    if (seq(method, "POST") == 0 && seq(path, "/nic/apply") == 0) {
        char mb[8], ab[8], rb[8], db[8], sb[8], cb[8], nb[8], want[64], funcs[128], em[32], nvsel[32], json[384], *jp, *p;
        int mode, adb, rndis, diag, serial, acm, net = -1, cur_mode = 0, adb_on = 0, pid, changed;
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        mb[0] = ab[0] = rb[0] = db[0] = sb[0] = cb[0] = nb[0] = 0;
        if (query) {
            get_param(query, "mode", mb, (int)sizeof(mb));
            get_param(query, "adb", ab, (int)sizeof(ab));
            get_param(query, "rndis", rb, (int)sizeof(rb));
            get_param(query, "diag", db, (int)sizeof(db));
            get_param(query, "serial", sb, (int)sizeof(sb));
            get_param(query, "acm", cb, (int)sizeof(cb));
            get_param(query, "net", nb, (int)sizeof(nb));
        }
        if (!mb[0] && body) {
            get_param(body, "mode", mb, (int)sizeof(mb));
            get_param(body, "adb", ab, (int)sizeof(ab));
            get_param(body, "rndis", rb, (int)sizeof(rb));
            get_param(body, "diag", db, (int)sizeof(db));
            get_param(body, "serial", sb, (int)sizeof(sb));
            get_param(body, "acm", cb, (int)sizeof(cb));
            get_param(body, "net", nb, (int)sizeof(nb));
        }
        if (!(mb[0] >= '0' && mb[0] <= '3' && mb[1] == 0)) { send_err(cfd, "invalid_mode"); sys_close(cfd); return; }
        if ((seq(ab, "0") != 0 && seq(ab, "1") != 0) ||
            (seq(rb, "0") != 0 && seq(rb, "1") != 0) ||
            (seq(db, "0") != 0 && seq(db, "1") != 0) ||
            (seq(sb, "0") != 0 && seq(sb, "1") != 0) ||
            (seq(cb, "0") != 0 && seq(cb, "1") != 0)) {
            send_err(cfd, "invalid_funcs"); sys_close(cfd); return;
        }
        if (nb[0]) {
            if (seq(nb, "rndis") == 0) net = 0;
            else if (seq(nb, "ecm") == 0) net = 1;
            else if (seq(nb, "mbim") == 0) net = 2;
            else { send_err(cfd, "invalid_net"); sys_close(cfd); return; }
        }
        mode = mb[0] - '0';
        adb = (ab[0] == '1'); rndis = (rb[0] == '1'); diag = (db[0] == '1'); serial = (sb[0] == '1'); acm = (cb[0] == '1');
        if (!adb && !rndis && !diag && !serial && !acm) { send_err(cfd, "invalid_funcs"); sys_close(cfd); return; }
        if (nic_read_mode(&cur_mode, &adb_on, funcs, (int)sizeof(funcs), em, (int)sizeof(em)) < 0) {
            send_err(cfd, "read_failed"); sys_close(cfd); return;
        }
        if (net < 0) {
            net = nic_net_from_funcs(funcs);
            if (net < 0) net = 0;
        }
        p = want;
        if (rndis) { p = append(p, nic_net_name(net)); p = append(p, ","); }
        if (diag) p = append(p, "diag,");
        if (adb) p = append(p, "adb,");
        if (serial) p = append(p, "serial,");
        if (acm) p = append(p, "acm,");
        if (p > want && *(p - 1) == ',') p--;
        *p = 0;
        nic_read_select_type(nvsel, (int)sizeof(nvsel));
        changed = (cur_mode != mode || seq(funcs, want) != 0 || seq(nvsel, nic_net_nv_value(net)) != 0) ? 1 : 0;
        jp = json;
        jp = append(jp, "{\"result\":\"success\",\"changed\":");
        jp = append(jp, changed ? "true" : "false");
        jp = append(jp, ",\"mode\":");
        jp = append_int(jp, mode);
        jp = append(jp, ",\"mode_name\":\"");
        jp = append(jp, nic_mode_name(mode));
        jp = append(jp, "\",\"net\":\"");
        jp = append(jp, nic_net_name(net));
        jp = append(jp, "\",\"net_nv\":\"");
        jp = append(jp, nic_net_nv_value(net));
        jp = append(jp, "\",\"functions\":\"");
        jp = append_json_esc(jp, want);
        jp = append(jp, "\"}");
        *jp = 0;
        if (!changed) {
            send_json(cfd, 200, json);
            sys_close(cfd); return;
        }
        pid = (int)sc6(SYS_fork, 0, 0, 0, 0, 0, 0);
        if (pid == 0) {
            sys_close(cfd);
            if (g_listen_fd >= 0) sys_close(g_listen_fd);
            if (g_lock_fd >= 0) sys_close(g_lock_fd);
            sys_sleep_ms(300);
            adb_apply_all(mode, want, net);
            sys_exit(0);
        }
        if (pid < 0) { send_err(cfd, "exec_failed"); sys_close(cfd); return; }
        send_json(cfd, 200, json);
        sys_close(cfd); return;
    }

    if (seq(method, "POST") == 0 && (seq(path, "/nic/set_mode") == 0 || seq(path, "/nic/set_adb") == 0)) {
        int is_mode = seq(path, "/nic/set_mode") == 0;
        char val[16], funcs[128], em[32], json[192], *jp;
        int desired = -1, cur = 0, pid;
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        val[0] = 0;
        if (is_mode) {
            if (query) get_param(query, "mode", val, (int)sizeof(val));
            if (!val[0] && body) get_param(body, "mode", val, (int)sizeof(val));
            if (val[0] >= '0' && val[0] <= '3' && val[1] == 0) desired = val[0] - '0';
        } else {
            if (query) get_param(query, "enable", val, (int)sizeof(val));
            if (!val[0] && body) get_param(body, "enable", val, (int)sizeof(val));
            if (seq(val, "0") == 0) desired = 0;
            else if (seq(val, "1") == 0) desired = 1;
        }
        if (desired < 0) { send_err(cfd, is_mode ? "invalid_mode" : "invalid_enable"); sys_close(cfd); return; }
        if (nic_read_mode(&cur, 0, funcs, (int)sizeof(funcs), em, (int)sizeof(em)) < 0) {
            send_err(cfd, "read_failed"); sys_close(cfd); return;
        }
        jp = json;
        jp = append(jp, "{\"result\":\"success\",\"changed\":");
        jp = append(jp, (cur == desired) ? "false" : "true");
        jp = append(jp, ",\"mode\":");
        jp = append_int(jp, desired);
        jp = append(jp, ",\"mode_name\":\"");
        jp = append(jp, nic_mode_name(desired));
        jp = append(jp, "\"}");
        *jp = 0;
        if (cur == desired) {
            send_json(cfd, 200, json);
            sys_close(cfd); return;
        }
        pid = (int)sc6(SYS_fork, 0, 0, 0, 0, 0, 0);
        if (pid == 0) {
            sys_close(cfd);
            if (g_listen_fd >= 0) sys_close(g_listen_fd);
            if (g_lock_fd >= 0) sys_close(g_lock_fd);
            sys_sleep_ms(300);
            adb_apply_mode(desired);
            sys_exit(0);
        }
        if (pid < 0) { send_err(cfd, "exec_failed"); sys_close(cfd); return; }
        send_json(cfd, 200, json);
        sys_close(cfd); return;
    }

    if (seq(method, "POST") == 0 &&
        (seq(path, "/baseband/set_sn") == 0 || seq(path, "/baseband/set_imei") == 0 ||
         seq(path, "/baseband/set_wifi_mac") == 0 || seq(path, "/baseband/set_lan_mac") == 0)) {
        char val[64];
        char mac[16];
        int is_sn = seq(path, "/baseband/set_sn") == 0;
        int is_imei = seq(path, "/baseband/set_imei") == 0;
        int is_wifi = seq(path, "/baseband/set_wifi_mac") == 0;
        const char *pkey = is_sn ? "sn" : (is_imei ? "imei" : (is_wifi ? "wifi_mac" : "lan_mac"));
        if (!auth_ok(client_ip)) { send_err(cfd, "not_login"); sys_close(cfd); return; }
        val[0] = 0;
        if (query) get_param(query, pkey, val, sizeof(val));
        if (!val[0]) get_param(body, pkey, val, sizeof(val));
        if (is_sn) {
            int snlen = (int)slen(val), sk;
            if (snlen < 14 || snlen > 32) { send_err(cfd, "invalid_sn"); sys_close(cfd); return; }
            for (sk = 0; sk < snlen; sk++) if (!is_alnum(val[sk])) { send_err(cfd, "invalid_sn"); sys_close(cfd); return; }
            if (write_sn(val) == 0) {
                logmsg("[z39webd] set_sn ok\n");
                send_json(cfd, 200, "{\"result\":\"success\"}");
            } else {
                logmsg("[z39webd] set_sn failed\n");
                send_err(cfd, "write_failed");
            }
        } else if (is_imei) {
            if (!all_digits_len(val, 15)) { send_err(cfd, "invalid_imei"); sys_close(cfd); return; }
            if (write_imei(val) == 0) {
                logmsg("[z39webd] set_imei ok\n");
                send_json(cfd, 200, "{\"result\":\"success\"}");
            } else {
                logmsg("[z39webd] set_imei failed\n");
                send_err(cfd, "write_failed");
            }
        } else {
            if (normalize_mac(val, mac, (int)sizeof(mac)) < 0) {
                send_err(cfd, is_wifi ? "invalid_wifi_mac" : "invalid_lan_mac");
                sys_close(cfd); return;
            }
            if (write_mac(is_wifi ? 0 : 1, mac) == 0) {
                logmsg(is_wifi ? "[z39webd] set_wifi_mac ok\n" : "[z39webd] set_lan_mac ok\n");
                send_json(cfd, 200, "{\"result\":\"success\"}");
            } else {
                logmsg(is_wifi ? "[z39webd] set_wifi_mac failed\n" : "[z39webd] set_lan_mac failed\n");
                send_err(cfd, "write_failed");
            }
        }
        sys_close(cfd); return;
    }

    if (seq(method, "GET") == 0 || seq(method, "HEAD") == 0) {
        if (web_serve_static(cfd, path, seq(method, "HEAD") == 0)) {
            sys_close(cfd); return;
        }
    }

    send_err(cfd, "not_found");
    sys_close(cfd);
}
