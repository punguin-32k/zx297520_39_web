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

/* ---------- cell lock (AT+CPIN? / AT+ZLTELC? / AT+ZEMSCIQ=1) ---------- */
static int parse_int_csv(const char *s, int *vals, int maxn) {
    int n = 0;
    const char *p = s;
    while (*p && n < maxn) {
        int v = 0, any = 0;
        while (*p == ' ' || *p == '\t') p++;
        while (is_digit(*p)) { v = v * 10 + (*p - '0'); p++; any = 1; }
        if (!any) break;
        vals[n++] = v;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == ',') p++;
        else break;
    }
    return n;
}

/* parse AT+ZEMSCIQ=1: 1,16,107449621,255,32024,"46011",pci,arfcn,band,... */
static int parse_emsciq(const char *s, int *rat, int *ci, int *pci, int *arfcn, int *band) {
    int idx = 0;
    const char *p = s;
    while (*p && idx <= 8) {
        const char *st = p;
        int len, v = 0, any = 0, k;
        while (*p && *p != ',') p++;
        len = (int)(p - st);
        if (idx == 0 || idx == 1 || idx == 2 || idx == 6 || idx == 7 || idx == 8) {
            for (k = 0; k < len; k++) {
                if (!is_digit(st[k])) return -1;
                v = v * 10 + (st[k] - '0');
                any = 1;
            }
            if (!any) return -1;
            if (idx == 1) *rat = v;
            else if (idx == 2) *ci = v;
            else if (idx == 6) *pci = v;
            else if (idx == 7) *arfcn = v;
            else if (idx == 8) *band = v;
        }
        idx++;
        if (*p == ',') p++;
    }
    return idx > 8 ? 0 : -1;
}

int read_cell_status(char *cpin, int cpin_sz, char *lc_state, int lcs_sz,
                            char *lock_set, int ls_sz, char *band, int b_sz,
                            char *arfcn, int a_sz, char *pci, int p_sz,
                            char *nettype, int nt_sz, char *ci, int ci_sz) {
    char val[256];
    int nums[6];
    cpin[0] = 0; lc_state[0] = 0; lock_set[0] = 0;
    band[0] = 0; arfcn[0] = 0; pci[0] = 0; nettype[0] = 0; ci[0] = 0;
    if (read_at_value("AT+CPIN?", "+CPIN:", val, (int)sizeof(val)) == 0) {
        unsigned n = slen(val);
        if (n >= (unsigned)cpin_sz) n = (unsigned)cpin_sz - 1;
        memcpy(cpin, val, n); cpin[n] = 0;
    }
    if (read_at_value("AT+ZLTELC?", "+ZLTELC:", val, (int)sizeof(val)) == 0) {
        if (parse_int_csv(val, nums, 6) >= 3) {
            char *q = lc_state;
            q = append_int(q, nums[0]); *q = 0;
            if (nums[0] == 1) {
                q = lock_set;
                q = append_int(q, nums[1]);
                *q++ = ',';
                q = append_int(q, nums[2]);
                *q = 0;
            }
        }
    }
    if (read_at_value("AT+ZEMSCIQ=1", "+ZEMSCIQ:", val, (int)sizeof(val)) == 0) {
        int rat = 0, ci_v = 0, pci_v = 0, arfcn_v = 0, band_v = 0;
        if (parse_emsciq(val, &rat, &ci_v, &pci_v, &arfcn_v, &band_v) == 0) {
            char *q;
            q = band; q = append_int(q, band_v); *q = 0;
            q = arfcn; q = append_int(q, arfcn_v); *q = 0;
            q = pci; q = append_int(q, pci_v); *q = 0;
            q = ci; q = append_int(q, ci_v); *q = 0;
            if (rat == 16) { memcpy(nettype, "LTE", 4); }
        }
    }
    (void)lcs_sz; (void)ls_sz; (void)b_sz; (void)a_sz; (void)p_sz; (void)nt_sz; (void)ci_sz;
    return 0;
}

static int next_csv_int(const char **pp, int *out) {
    const char *p = *pp;
    int v = 0, any = 0;
    while (*p == ' ' || *p == '\t') p++;
    while (is_digit(*p)) { v = v * 10 + (*p - '0'); p++; any = 1; }
    if (!any) return -1;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == ',') p++;
    *pp = p;
    *out = v;
    return 0;
}

static char g_nb_raw[4096];
static char g_nb_json[8192];
char g_nb_cache[8192];


static int lte_band_from_arfcn(int a) {
    if (a >= 0 && a <= 599) return 1;
    if (a >= 600 && a <= 1199) return 2;
    if (a >= 1200 && a <= 1949) return 3;
    if (a >= 1950 && a <= 2399) return 4;
    if (a >= 2400 && a <= 2649) return 5;
    if (a >= 2650 && a <= 2749) return 6;
    if (a >= 2750 && a <= 3449) return 7;
    if (a >= 3450 && a <= 3799) return 8;
    if (a >= 3800 && a <= 4149) return 9;
    if (a >= 4150 && a <= 4749) return 10;
    if (a >= 4750 && a <= 4949) return 11;
    if (a >= 5010 && a <= 5179) return 12;
    if (a >= 5180 && a <= 5279) return 13;
    if (a >= 5280 && a <= 5379) return 14;
    if (a >= 5730 && a <= 5849) return 17;
    if (a >= 5850 && a <= 5999) return 18;
    if (a >= 6000 && a <= 6149) return 19;
    if (a >= 6150 && a <= 6449) return 20;
    if (a >= 6450 && a <= 6599) return 21;
    if (a >= 8040 && a <= 8689) return 25;
    if (a >= 8690 && a <= 9039) return 26;
    if (a >= 9040 && a <= 9209) return 27;
    if (a >= 9210 && a <= 9659) return 28;
    if (a >= 9770 && a <= 9869) return 30;
    if (a >= 36200 && a <= 36349) return 34;
    if (a >= 36350 && a <= 36949) return 35;
    if (a >= 36950 && a <= 37549) return 36;
    if (a >= 37550 && a <= 37749) return 37;
    if (a >= 37750 && a <= 38249) return 38;
    if (a >= 38250 && a <= 38649) return 39;
    if (a >= 38650 && a <= 39649) return 40;
    if (a >= 39650 && a <= 41589) return 41;
    return 0;
}

/* AT+ZNCELLINFO? (valid after AT+ZSCISCAN=? finishes)
 *   -> "0,0,0,<count>,<8 fields per cell>..."
 * fields: ci, earfcn, plmn, tac, pci, rsrp_idx, rsrq_idx, extra
 */
static int build_neighbors_json(const char *s, char *out, int outsz) {
    const char *p = s;
    char *q = out;
    int hdr[4], i;
    int count = 0, printed = 0;
    if (s && *s) {
        for (i = 0; i < 4; i++) {
            if (next_csv_int(&p, &hdr[i]) < 0) break;
        }
        if (i == 4 && hdr[3] > 0) count = hdr[3];
        if (count > 32) count = 32;
    }
    q = append(q, "{\"result\":\"success\",\"cells\":[");
    for (i = 0; i < count; i++) {
        int f[8], j, ok = 1, band;
        char entry[160], *e;
        for (j = 0; j < 8; j++) {
            if (next_csv_int(&p, &f[j]) < 0) { ok = 0; break; }
        }
        if (!ok) break;
        band = lte_band_from_arfcn(f[1]);
        e = entry;
        e = append(e, "{\"ci\":\"");
        e = append_int(e, f[0]);
        e = append(e, "\",\"arfcn\":\"");
        e = append_int(e, f[1]);
        e = append(e, "\",\"pci\":\"");
        e = append_int(e, f[4]);
        e = append(e, "\",\"band\":\"");
        if (band > 0) e = append_int(e, band);
        e = append(e, "\",\"tac\":\"");
        e = append_int(e, f[3]);
        e = append(e, "\",\"rsrp\":\"");
        if (f[5] >= 0 && f[5] <= 97) e = append_int(e, f[5] - 140);
        e = append(e, "\"}");
        *e = 0;
        if ((int)(q - out) + (int)slen(entry) + 8 >= outsz) break;
        if (printed) *q++ = ',';
        memcpy(q, entry, slen(entry));
        q += slen(entry);
        printed++;
    }
    q = append(q, "]}");
    *q = 0;
    return 0;
}

static void nb_write_state(char st, long ts) {
    char buf[40], *p = buf;
    *p++ = st;
    *p++ = ' ';
    p = append_int(p, (int)ts);
    *p = 0;
    write_file_all(NB_STATE_PATH, buf, (int)slen(buf));
}

/* rolling estimate of a successful scan duration in seconds (tmpfs, resets on reboot) */
long nb_read_hist(void) {
    char b[32];
    int n = read_file_all(NB_HIST_PATH, b, (int)sizeof(b) - 1);
    long v = 0;
    if (n > 0) v = parse_dec(b);
    if (v < 0 || v > 120) v = 0;
    return v;
}

static void nb_save_hist(long duration) {
    long e;
    char buf[32], *p = buf;
    if (duration < 1) duration = 1;
    if (duration > 120) duration = 120;
    e = nb_read_hist();
    if (e <= 0) e = duration;
    else e = (e * 3 + duration + 2) >> 2;   /* smooth: 3/4 old + 1/4 new */
    p = append_int(p, (int)e); *p = 0;
    write_file_all(NB_HIST_PATH, buf, (int)slen(buf));
}

int nb_scan_active(long now, long *start_ts) {
    char st[64];
    int n = read_file_all(NB_STATE_PATH, st, (int)sizeof(st) - 1);
    long ts;
    if (n <= 0 || st[0] != '1') return 0;
    ts = parse_dec(st + 1);
    if (ts <= 0) return 0;
    if ((now - ts) > 140) return 0;
    if (start_ts) *start_ts = ts;
    return 1;
}

/* Runs in a forked child: trigger CP neighbor scan once, poll AT+ZNCELLINFO?
 * slowly (every 2 s, max 60 s) until data shows up, then atomically publish
 * the JSON cache for /cell/neighbors. Kept low-rate on purpose: frequent
 * gsmtty/AT polling during the scan put too much load on the modem. */
static void nb_worker(void) {
    char out[512];
    char *argv[3];
    long start = sys_time();
    argv[0] = (char *)gsmtty_bin(); argv[1] = "AT+ZSCISCAN=?"; argv[2] = 0;
    run_capture(argv, out, (int)sizeof(out));
    while (sys_time() - start <= 60) {
        if (read_file_all(NB_CACHE_PATH, out, (int)sizeof(out)) > 0) sys_exit(0);
        g_nb_raw[0] = 0;
        if (read_at_value("AT+ZNCELLINFO?", "+ZNCELLINFO:", g_nb_raw, (int)sizeof(g_nb_raw)) == 0
            && g_nb_raw[0]) {
            build_neighbors_json(g_nb_raw, g_nb_json, (int)sizeof(g_nb_json));
            if (sfind(g_nb_json, "\"ci\":\"") >= 0) {
                if (write_file_all(NB_TMP_PATH, g_nb_json, (int)slen(g_nb_json)) == 0)
                    sys_rename(NB_TMP_PATH, NB_CACHE_PATH);
                nb_save_hist(sys_time() - start);
                nb_write_state('0', sys_time());
                sys_exit(0);
            }
        }
        sys_sleep_ms(2000);
    }
    nb_write_state('0', sys_time());
    sys_exit(0);
}


void nb_start_scan(long now, int cfd) {
    long pid;
    ensure_emsci_on();
    nb_write_state('1', now);
    pid = sc6(SYS_fork, 0, 0, 0, 0, 0, 0);
    if (pid == 0) {
        if (cfd >= 0) sys_close(cfd);
        if (g_listen_fd >= 0) sys_close(g_listen_fd);
        if (g_lock_fd >= 0) sys_close(g_lock_fd);
        nb_worker();
    }
    if (pid < 0) nb_write_state('0', now);
}
int write_cell_control(const char *lc, const char *arfcn, const char *pci) {
    char cmd[96], out[1024], val[128], expected[64], *p;
    char *argv[3];
    if (seq(lc, "0") == 0) {
        p = cmd;
        p = append(p, "AT+ZLTELC=0");
        *p = 0;
        argv[0] = (char *)gsmtty_bin(); argv[1] = cmd; argv[2] = 0;
        if (run_capture(argv, out, (int)sizeof(out)) < 0) return -1;
        if (sfind(out, "ERROR") >= 0) return -1;
        return reset_modem();
    }
    if (seq(lc, "1") != 0) return -1;
    if (!digits_only(arfcn, 1, 6)) return -1;
    if (pci && *pci && !digits_only(pci, 1, 3)) return -1;
    p = cmd;
    p = append(p, "AT+ZLTELC=1,");
    p = append(p, arfcn);
    *p++ = ',';
    if (pci && *pci) p = append(p, pci);
    *p = 0;
    argv[0] = (char *)gsmtty_bin(); argv[1] = cmd; argv[2] = 0;
    if (run_capture(argv, out, (int)sizeof(out)) < 0) return -1;
    if (sfind(out, "ERROR") >= 0) return -1;
    if (sfind(out, "OK") < 0) return -1;
    if (read_at_value("AT+ZLTELC?", "+ZLTELC:", val, (int)sizeof(val)) < 0) return -1;
    p = expected;
    p = append(p, "1,");
    p = append(p, arfcn);
    *p++ = ',';
    if (pci && *pci) p = append(p, pci);
    else p = append(p, "65535");
    *p = 0;
    if (seq(val, expected) != 0) return -1;
    return reset_modem();
}
