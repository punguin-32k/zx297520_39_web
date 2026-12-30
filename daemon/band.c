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

/* ---------- band lock (AT+ZLTEAMTBAND? / AT+ZLTEBAND? / AT+ZBAND?) ---------- */
int read_at_value(const char *cmd, const char *prefix, char *out, int outsz) {
    static char buf[2048];
    char *p;
    int i, n = 0, plen = (int)slen(prefix);
    if (at_request(cmd, buf, (int)sizeof(buf), CMD_TIMEOUT_SEC) < 0) return -1;
    i = sfind(buf, prefix);
    if (i < 0) return -1;
    p = buf + i + plen;
    while (*p == ' ' || *p == '\t') p++;
    while (*p && *p != '\r' && *p != '\n' && n < outsz - 1) out[n++] = *p++;
    while (n > 0 && (out[n - 1] == ' ' || out[n - 1] == '\t')) n--;
    out[n] = 0;
    return 0;
}

static int parse_band_words(const char *s, int *w, int nw) {
    int i;
    const char *p = s;
    for (i = 0; i < nw; i++) {
        int v = 0, any = 0;
        while (*p == ' ' || *p == '\t') p++;
        while (is_digit(*p)) { v = v * 10 + (*p - '0'); p++; any = 1; }
        if (!any) return -1;
        w[i] = v;
        while (*p == ' ' || *p == '\t') p++;
        if (i < nw - 1) {
            if (*p != ',') return -1;
            p++;
        } else {
            if (*p) return -1;
        }
    }
    return 0;
}

static void format_band_words(const int *w, int nw, char *out) {
    char *p = out;
    int i;
    for (i = 0; i < nw; i++) {
        if (i) *p++ = ',';
        p = append_int(p, w[i]);
    }
    *p = 0;
}

static int format_band_list(const int *w, int nw, char *out, int outsz) {
    char *p = out;
    int i, j, first = 1;
    for (i = 0; i < nw; i++) {
        for (j = 0; j < 8; j++) {
            if ((w[i] >> j) & 1) {
                int b = i * 8 + j + 1;
                if ((p - out) + 5 >= outsz) return -1;
                if (!first) *p++ = ',';
                first = 0;
                *p++ = 'B';
                p = append_int(p, b);
            }
        }
    }
    *p = 0;
    return 0;
}

int parse_band_list(const char *list, int *w, int nw) {
    int i, cnt = 0;
    const char *p = list;
    for (i = 0; i < nw; i++) w[i] = 0;
    while (*p) {
        int n = 0, any = 0;
        while (*p == ' ' || *p == '\t' || *p == ',') p++;
        if (!*p) break;
        if (*p != 'B' && *p != 'b') return -1;
        p++;
        while (is_digit(*p)) { n = n * 10 + (*p - '0'); p++; any = 1; if (n > 1000) return -1; }
        if (!any || n < 1 || n > nw * 8) return -1;
        w[(n - 1) >> 3] |= 1 << ((n - 1) & 7);
        cnt++;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == ',' || *p == 0) continue;
        return -1;
    }
    return cnt > 0 ? 0 : -1;
}

/* Default "all LTE bands" mask returned by AT+ZLTEBAND? on some xinxun
 * firmwares even when no band lock is active:
 * B1,B2,B3,B4,B5,B7,B8,B12,B13,B17,B20,B25,B26,B28,B34,B38,B39,B40,B41,B66 */
static const int band_all_lte_mask[9] = { 0xDF, 0x18, 0x09, 0x0B, 0xE2, 0x01, 0x00, 0x00, 0x02 };

int read_band_all(char *support, int ssz, char *locked, int lsz, char *reside, int rsz) {
    char val[128];
    int w[9];
    if (read_at_value("AT+ZLTEAMTBAND?", "+ZLTEAMTBAND:", val, (int)sizeof(val)) < 0) return -1;
    if (parse_band_words(val, w, 9) < 0) return -1;
    if (format_band_list(w, 9, support, ssz) < 0) return -1;
    if (read_at_value("AT+ZLTEBAND?", "+ZLTEBAND:", val, (int)sizeof(val)) < 0) return -1;
    if (parse_band_words(val, w, 9) < 0) return -1;
    if (memcmp(w, band_all_lte_mask, (unsigned)sizeof(w)) == 0) locked[0] = 0;
    else if (format_band_list(w, 9, locked, lsz) < 0) return -1;
    if (read_at_value("AT+ZBAND?", "+ZBAND:", reside, rsz) < 0) reside[0] = 0;
    return 0;
}

static int send_at_cmd(const char *cmd) {
    char out[1024];
    if (at_request(cmd, out, (int)sizeof(out), CMD_TIMEOUT_SEC) < 0) return -1;
    if (sfind(out, "ERROR") >= 0) return -1;
    if (sfind(out, "OK") < 0) return -1;
    return 0;
}

void ensure_emsci_on(void) {
    char val[32];
    val[0] = 0;
    if (read_at_value("AT+ZEMSCI?", "+ZEMSCI:", val, (int)sizeof(val)) == 0 && seq(val, "1") == 0) return;
    send_at_cmd("AT+ZEMSCI=1");
}

static int wait_at_value(const char *cmd, const char *prefix, const char *want, int tries) {
    char val[64];
    int i;
    for (i = 0; i < tries; i++) {
        if (read_at_value(cmd, prefix, val, (int)sizeof(val)) == 0 && seq(val, want) == 0) return 0;
        sys_sleep_ms(600);
    }
    return -1;
}

/* CFUN=0 -> CFUN=1 (same sequence as the vendor at_server); every step is bounded
 * by run_capture's timeout and we wait for CFUN to report 1 before re-enabling EMS CI */
int reset_modem(void) {
    send_at_cmd("AT+CFUN=0");
    sys_sleep1();
    if (send_at_cmd("AT+CFUN=1") != 0) {
        logmsg("[z39webd] reset_modem: CFUN=1 failed\n");
        return -1;
    }
    if (wait_at_value("AT+CFUN?", "+CFUN:", "1", 4) != 0) {
        logmsg("[z39webd] reset_modem: CFUN not ready\n");
        return -1;
    }
    sys_sleep_ms(200);
    ensure_emsci_on();
    return 0;
}

int write_band_lock(const int *w, int nw) {
    char words[128], cmd[160], out[1024], val[128], *p;
    int rw[9];
    format_band_words(w, nw, words);
    p = cmd;
    p = append(p, "AT+ZLTEBAND=");
    p = append(p, words);
    *p = 0;
    if (at_request(cmd, out, (int)sizeof(out), CMD_TIMEOUT_SEC) < 0) return -1;
    if (sfind(out, "ERROR") >= 0) return -1;
    if (sfind(out, "OK") < 0) return -1;
    if (read_at_value("AT+ZLTEBAND?", "+ZLTEBAND:", val, (int)sizeof(val)) < 0) return -1;
    if (parse_band_words(val, rw, nw) < 0) return -1;
    if (memcmp(rw, w, (unsigned)(nw * (int)sizeof(int))) != 0) return -1;
    if (reset_modem() != 0) return -1;
    return 0;
}
