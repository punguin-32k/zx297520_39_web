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

int nv_get(const char *key, char *out, int outsz) {
    char *argv[4];
    char buf[256];
    argv[0] = "/bin/nv"; argv[1] = "get"; argv[2] = (char *)key; argv[3] = 0;
    if (run_capture(argv, buf, (int)sizeof(buf)) < 0) return -1;
    trim_eol(buf);
    if ((int)slen(buf) >= outsz) return -1;
    memcpy(out, buf, slen(buf) + 1);
    return 0;
}
static int nv_set(const char *key, const char *val);

/* leading seconds of /proc/uptime; 0 on failure */
static long uptime_sec(void) {
    char buf[64];
    long v = 0;
    if (read_file_all("/proc/uptime", buf, (int)sizeof(buf)) <= 0) return 0;
    {
        char *p = buf;
        while (*p == ' ' || *p == '\t') p++;
        while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); p++; }
    }
    return v;
}

/* Decide whether a stored login timemark is still inside the session window
 * and which clock base it uses. goahead stores user_login_timemark either as
 * epoch seconds (most builds) or as uptime seconds (DEMO SDK build writes
 * /proc/uptime). A magnitude threshold (>= 1e9) cannot tell them apart: an
 * RTC that never got SNTP-synced reports 1987/2000 epoch values that are far
 * below 1e9 and were misread as uptime, so every session looked stale. Check
 * the value against both clocks instead; epoch is preferred when both could
 * match (only possible while the wall clock is near 1970). *is_uptime
 * (optional) receives the matched base: 0 = epoch, 1 = uptime. */
static int tm_fresh(long tm, int *is_uptime) {
    long now, up;
    if (is_uptime) *is_uptime = 0;
    if (tm <= 0) return 0;
    now = sys_time();
    /* Epoch base. Negative delta means the clock was stepped backwards after
     * login (e.g. RTC reset while a session was open): keep the session, like
     * goahead's (now - tm > timeout) check does. */
    if (now > 0 && now - tm <= AUTH_TIMEOUT_SEC) return 1;
    up = uptime_sec();
    if (up > 0 && tm <= up + 5 && up - tm <= AUTH_TIMEOUT_SEC) {
        if (is_uptime) *is_uptime = 1;
        return 1;
    }
    return 0;
}

/* Passive session check: does not refresh user_login_timemark (used by the
 * /auth/status polling endpoint so that polling never keeps a session alive). */
int auth_peek(const char *client_ip) {
    char loginfo[32], ip[64], tm_s[32], card[8];
    long tm;
    if (nv_get("loginfo", loginfo, sizeof(loginfo)) < 0) return 0;
    if (nv_get("data_card", card, sizeof(card)) == 0 && seq(card, "1") == 0) return 1;
    if (seq(loginfo, "ok") != 0) return 0;
    if (nv_get("user_ip_addr", ip, sizeof(ip)) < 0) return 0;
    if (seq(ip, client_ip) != 0) return 0;
    if (nv_get("user_login_timemark", tm_s, sizeof(tm_s)) < 0) return 0;
    tm = parse_dec(tm_s);
    return tm_fresh(tm, 0);
}

/* Authenticated API request: valid session sliding idle timeout like ZTE
 * goahead (refreshes user_login_timemark in runtime NV, no flash save). The
 * timemark keeps the same clock base the stock web uses (epoch or uptime). */
int auth_ok(const char *client_ip) {
    char tm_s[32];
    long tm, now;
    int up_base = 0;
    if (!auth_peek(client_ip)) return 0;
    if (nv_get("user_login_timemark", tm_s, sizeof(tm_s)) == 0) {
        tm = parse_dec(tm_s);
        if (tm_fresh(tm, &up_base)) {
            now = up_base ? uptime_sec() : sys_time();
            if (now > 0 && now != tm) {
                char t[24], *p = t;
                p = append_int(p, (int)now);
                *p = 0;
                nv_set("user_login_timemark", t);
            }
        }
    }
    return 1;
}

/* runtime NV write (no flash save): visible immediately to /bin/nv get and libnvram */
static int nv_set(const char *key, const char *val) {
    char arg[200], *p = arg;
    char *argv[4];
    char out[128];
    p = append(p, key);
    if (p - arg < (int)sizeof(arg) - 2) *p++ = '=';
    while (*val && p - arg < (int)sizeof(arg) - 1) *p++ = *val++;
    *p = 0;
    argv[0] = "/bin/nv"; argv[1] = "set"; argv[2] = arg; argv[3] = 0;
    if (run_capture(argv, out, (int)sizeof(out)) < 0) return -1;
    return 0;
}

/* ZTE goahead login failure counter (NV psw_fail_num_str 5..0, lock 300 s
 * after the 5th failure using NV last_login_time, same as zte_mgmt_login).
 * All updates are runtime NV writes (no flash save). */
int auth_login_attempts(void) {
    char s[16];
    long v;
    if (nv_get("psw_fail_num_str", s, (int)sizeof(s)) < 0 || !s[0]) return AUTH_MAX_FAIL;
    v = parse_dec(s);
    if (v < 0) v = 0;
    if (v > AUTH_MAX_FAIL) v = AUTH_MAX_FAIL;
    return (int)v;
}

static long login_last_time(void) {
    char s[24];
    long v;
    if (nv_get("last_login_time", s, (int)sizeof(s)) < 0 || !s[0]) return 0;
    v = parse_dec(s);
    if (v < 0 || v == 0x7FFFFFFFL) return 0;
    return v;
}

/* Seconds left in the 300 s lock window (0 when not locked). */
int auth_lock_left(long now) {
    long last, elapsed;
    if (auth_login_attempts() > 0) return 0;
    last = login_last_time();
    if (last <= 0 || now < last) return 0;
    elapsed = now - last;
    if (elapsed >= AUTH_LOCK_SEC) return 0;
    return (int)(AUTH_LOCK_SEC - elapsed);
}

/* ZTE goahead login_lock_time: 300 - seconds since last attempt, -1 outside
 * the 300 s window. */
int auth_login_lock_time(long now) {
    long last = login_last_time();
    long r;
    if (last <= 0 || now < last) return -1;
    r = AUTH_LOCK_SEC - (now - last);
    if (r < 0) return -1;
    return (int)r;
}

/* Called before password verification. Returns 0 while locked (lock_left is
 * set), otherwise records last_login_time and returns 1. An expired 5-failure
 * lock resets psw_fail_num_str to 5 like zte_mgmt_login. */
int auth_login_guard(long now, int *attempts_left, int *lock_left) {
    int att = auth_login_attempts();
    char t[24], *p = t;
    if (attempts_left) *attempts_left = att;
    if (lock_left) *lock_left = 0;
    if (att <= 0) {
        int left = auth_lock_left(now);
        if (left > 0) {
            if (lock_left) *lock_left = left;
            return 0;
        }
        nv_set("psw_fail_num_str", "5");
        att = AUTH_MAX_FAIL;
        if (attempts_left) *attempts_left = att;
    }
    p = append_int(p, (int)now);
    *p = 0;
    nv_set("last_login_time", t);
    return 1;
}

/* Decrement psw_fail_num_str (floor 0), returns remaining attempts. */
int auth_login_failed(void) {
    int n = auth_login_attempts();
    char s[16], *p = s;
    if (n <= 0) return 0;
    n--;
    p = append_int(p, n);
    *p = 0;
    nv_set("psw_fail_num_str", s);
    return n;
}

int auth_verify_password(const char *password) {
    char stored[128];
    if (!password || !*password) return 0;
    if ((int)slen(password) > 64) return 0;
    if (nv_get("admin_Password", stored, (int)sizeof(stored)) < 0) return 0;
    return seq(stored, password) == 0 ? 1 : 0;
}

int auth_login_session(const char *ip, long now) {
    char t[24], *p = t;
    p = append_int(p, (int)now);
    *p = 0;
    if (nv_set("loginfo", "ok") != 0) return -1;
    if (nv_set("user_ip_addr", ip) != 0) return -1;
    if (nv_set("user_login_timemark", t) != 0) return -1;
    nv_set("psw_fail_num_str", "5");
    return 0;
}

void auth_logout_session(void) {
    nv_set("loginfo", "logout");
    nv_set("user_ip_addr", "");
    nv_set("user_login_timemark", "0");
}
