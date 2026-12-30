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

/* ---------- SN / IMEI / MAC ---------- */
static int is_hex(char c) { return is_digit(c) || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f'); }
static char up_hex(char c) { return (c >= 'a' && c <= 'f') ? (char)(c - 32) : c; }

int normalize_mac(const char *in, char *out, int outsz) {
    int n = 0;
    if (!in) return -1;
    while (*in) {
        char c = *in++;
        if (c == ':' || c == '-') continue;
        if (!is_hex(c)) return -1;
        if (n >= 12 || n + 1 >= outsz) return -1;
        out[n++] = up_hex(c);
    }
    if (n != 12) return -1;
    out[n] = 0;
    return 0;
}

static int mac_is_usable(const char *mac) {
    int i, all_f = 1, all_0 = 1;
    if (!mac || !mac[0] || slen(mac) != 12) return 0;
    for (i = 0; i < 12; i++) {
        if (mac[i] != 'F') all_f = 0;
        if (mac[i] != '0') all_0 = 0;
    }
    return !(all_f || all_0);
}

static void trim_ws(char *s) {
    char *p = s, *q;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (p != s) { q = s; while (*p) *q++ = *p++; *q = 0; }
    q = s + slen(s);
    while (q > s && (q[-1] == ' ' || q[-1] == '\t' || q[-1] == '\r' || q[-1] == '\n')) *--q = 0;
}

static int mac_try_nv(const char *key, char *out, int outsz) {
    char v[64], tmp[32];
    if (nv_get(key, v, (int)sizeof(v)) != 0) return -1;
    trim_ws(v);
    if (!v[0]) return -1;
    if (normalize_mac(v, tmp, (int)sizeof(tmp)) != 0) return -1;
    if (!mac_is_usable(tmp)) return -1;
    if ((int)slen(tmp) >= outsz) return -1;
    memcpy(out, tmp, (unsigned)(slen(tmp) + 1));
    return 0;
}

static int mac_try_at(const char *cmd, const char *prefix, char *out, int outsz) {
    char buf[1024], *p;
    int i, plen = (int)slen(prefix);
    if (at_request(cmd, buf, (int)sizeof(buf), CMD_TIMEOUT_SEC) != 0) return -1;
    i = sfind(buf, prefix);
    if (i < 0) return -1;
    p = buf + i + plen;
    while (*p == ' ' || *p == '\t') p++;
    i = 0;
    while (is_hex(*p) && i < 12 && i < outsz - 1) { out[i++] = up_hex(*p++); }
    out[i] = 0;
    if (mac_is_usable(out)) return 0;
    out[0] = 0;
    return -1;
}

static const char *const WIFI_MAC_KEYS[] = { "remo_wifi_mac", "wifi_mac", "m_wifi_mac", 0 };
static const char *const LAN_MAC_KEYS[] = { "remo_lan_mac", "remo_wired_mac", "remo_eth_mac", "remo_mac", "lan_mac", "wired_mac", "eth_mac", "wan_mac", 0 };

static int nv_run(const char *a1, const char *a2) {
    char *argv[4];
    char out[128];
    argv[0] = "/bin/nv"; argv[1] = (char *)a1; argv[2] = (char *)a2; argv[3] = 0;
    return run_capture(argv, out, (int)sizeof(out)) < 0 ? -1 : 0;
}
static int nv_set_kv(const char *key, const char *val) {
    char arg[192], *p = arg;
    p = append(p, key);
    *p++ = '=';
    p = append(p, val);
    *p = 0;
    return nv_run("set", arg);
}
static int nv_save(void) { return nv_run("save", 0); }

/* REMO uses remo_board_sn in NV; standard ZTE devices do not have this key */
static int is_remo(void) {
    char v[64];
    if (nv_get("remo_board_sn", v, (int)sizeof(v)) != 0) return 0;
    trim_ws(v);
    return v[0] != 0;
}

/* NV first, AT fallback (REMO stores identifiers in NV; standard ZTE uses AT) */
int read_mac(int idx, char *out, int outsz) {
    const char *const *keys = idx ? LAN_MAC_KEYS : WIFI_MAC_KEYS;
    int i;
    out[0] = 0;
    for (i = 0; keys[i]; i++) {
        if (mac_try_nv(keys[i], out, outsz) == 0) return 0;
    }
    if (idx) {
        if (mac_try_at("AT+MAC2?", "+MAC2:", out, outsz) == 0) return 0;
        /* REMO has no separate wired MAC in NV; the LAN bridge (br0) uses wifi_mac */
        if (mac_try_nv("wifi_mac", out, outsz) == 0) return 0;
    } else {
        if (mac_try_at("AT+MAC?", "+MAC:", out, outsz) == 0) return 0;
        if (mac_try_at("AT+RWIFIMAC?", "+RWIFIMAC:", out, outsz) == 0) return 0;
    }
    out[0] = 0;
    return -1;
}

/* pick the first NV key (in read priority order) that currently holds a value */
static int mac_nv_target(int idx, char *key, int keysz, char *orig, int origsz) {
    const char *const *keys = idx ? LAN_MAC_KEYS : WIFI_MAC_KEYS;
    int i;
    for (i = 0; keys[i]; i++) {
        char v[64];
        if (nv_get(keys[i], v, (int)sizeof(v)) != 0) continue;
        trim_ws(v);
        if (!v[0]) continue;
        if ((int)slen(keys[i]) >= keysz || (int)slen(v) >= origsz) continue;
        memcpy(key, keys[i], (unsigned)(slen(keys[i]) + 1));
        memcpy(orig, v, (unsigned)(slen(v) + 1));
        return 0;
    }
    return -1;
}

static void mac_to_colon(const char *mac, char *out) {
    int i;
    for (i = 0; i < 6; i++) {
        out[i * 3] = up_hex(mac[i * 2]);
        out[i * 3 + 1] = up_hex(mac[i * 2 + 1]);
        if (i < 5) out[i * 3 + 2] = ':';
    }
    out[17] = 0;
}

static void mac_inc_last(char *mac) {
    static const char hx[] = "0123456789ABCDEF";
    int i;
    for (i = 11; i >= 0; i--) {
        int v = is_digit(mac[i]) ? (mac[i] - '0') : (up_hex(mac[i]) - 'A' + 10);
        v++;
        mac[i] = hx[v & 0xF];
        if (v <= 0xF) break;
    }
}

/* REMO wifi driver reads /etc_rw/wifimac at probe: line1 = wifi MAC, line2 = second MAC.
 * A missing second line makes the driver fall back to 00:33:33:33:33:33, so keep 2 lines. */
static int remo_sync_wifimac_file(void) {
    char w[32], m2[32], c1[20], c2[20], buf[64], *p = buf;
    if (read_mac(0, w, (int)sizeof(w)) != 0) return -1;
    if (mac_try_at("AT+MAC2?", "+MAC2:", m2, (int)sizeof(m2)) != 0) {
        if (mac_try_nv("m_wifi_mac", m2, (int)sizeof(m2)) != 0) {
            memcpy(m2, w, 13);
            mac_inc_last(m2);
        }
    }
    mac_to_colon(w, c1);
    mac_to_colon(m2, c2);
    p = append(p, c1);
    *p++ = '\n';
    p = append(p, c2);
    *p++ = '\n';
    *p = 0;
    return write_file_all("/etc_rw/wifimac", buf, (int)(p - buf));
}

/* verify NV key (normalized MAC equals mac) and persist */
static int nv_store_mac(const char *key, const char *mac) {
    char val[20], chk[64], tmp[32];
    mac_to_colon(mac, val);
    if (nv_set_kv(key, val) != 0) return -1;
    chk[0] = 0;
    if (nv_get(key, chk, (int)sizeof(chk)) != 0) return -1;
    trim_ws(chk);
    if (normalize_mac(chk, tmp, (int)sizeof(tmp)) != 0 || seq(tmp, mac) != 0) return -1;
    nv_save();
    return 0;
}

int write_mac(int idx, const char *mac) {
    char cmd[64], out[1024], *p = cmd, *res;
    char key[32], orig[64], nvval[20], cur[32], chk[64];
    int at_ok = 0, nv_ok = 0, i, colon;
    p = append(p, idx ? "AT+MAC2=" : "AT+MAC=");
    p = append(p, mac);
    *p = 0;
    if (at_request(cmd, out, (int)sizeof(out), CMD_TIMEOUT_SEC) == 0) {
        res = out;
        if (sfind(res, "ERROR") < 0 && sfind(res, "OK") >= 0) at_ok = 1;
    }
    if (is_remo()) {
        /* REMO: AT writes CP nvro item 124/704; sync NV key + /etc_rw/wifimac */
        if (idx) {
            if (nv_store_mac("m_wifi_mac", mac) == 0) nv_ok = 1;
        } else {
            if (nv_store_mac("wifi_mac", mac) == 0) nv_ok = 1;
        }
        if (!at_ok && !nv_ok) return -1;
        if (remo_sync_wifimac_file() != 0) return -1;
        if (read_mac(idx, cur, (int)sizeof(cur)) == 0 && seq(cur, mac) == 0) return 0;
        return -1;
    }
    if (mac_nv_target(idx, key, (int)sizeof(key), orig, (int)sizeof(orig)) == 0) {
        colon = (sfind(orig, ":") >= 0);
        if (colon) {
            /* format XX:XX:... */
            mac_to_colon(mac, nvval);
        } else {
            for (i = 0; i < 12; i++) nvval[i] = mac[i];
            nvval[12] = 0;
        }
        if (nv_set_kv(key, nvval) == 0) {
            chk[0] = 0;
            if (nv_get(key, chk, (int)sizeof(chk)) == 0) {
                char tmp[32];
                trim_ws(chk);
                if (normalize_mac(chk, tmp, (int)sizeof(tmp)) == 0 && seq(tmp, mac) == 0) {
                    nv_save();
                    nv_ok = 1;
                }
            }
        }
    }
    if (!at_ok && !nv_ok) return -1;
    if (read_mac(idx, cur, (int)sizeof(cur)) == 0 && seq(cur, mac) == 0) return 0;
    return -1;
}
/* NV first, AT fallback: REMO board SN lives in nv remo_board_sn (18 chars),
 * standard ZTE devices use AT+BOARDNUM? (and nv sn is synced by write_sn) */
int read_sn(char *out, int outsz) {
    static const char *const keys[] = { "remo_board_sn", "remo_sn", "sn", 0 };
    char buf[1024], *p;
    int i, n;
    for (i = 0; keys[i]; i++) {
        char v[64];
        if (nv_get(keys[i], v, (int)sizeof(v)) != 0) continue;
        trim_ws(v);
        n = (int)slen(v);
        if (n < 6 || n >= outsz) continue;
        for (p = v; *p && is_alnum(*p); p++) {}
        if (*p) continue;
        memcpy(out, v, (unsigned)(n + 1));
        return 0;
    }
    if (at_request("AT+BOARDNUM?", buf, (int)sizeof(buf), CMD_TIMEOUT_SEC) == 0) {
        n = sfind(buf, "+BOARDNUM:");
        if (n >= 0) {
            p = buf + n + 10;
            while (*p == ' ' || *p == '\t') p++;
            i = 0;
            while (is_alnum(*p) && i < outsz - 1) { out[i++] = *p++; }
            out[i] = 0;
            if (i > 0) return 0;
        }
    }
    out[0] = 0;
    return -1;
}

int read_imei(char *out, int outsz) {
    char buf[1024];
    /* REMO: NV imei reflects the value written by write_imei before reboot */
    if (is_remo()) {
        if (nv_get("imei", out, outsz) == 0) {
            trim_ws(out);
            if (digits_only(out, 15, 15)) return 0;
        }
        out[0] = 0;
    }
    /* prefer CP CGSN */
    if (at_request("AT+CGSN", buf, (int)sizeof(buf), CMD_TIMEOUT_SEC) == 0) {
        char *line = buf;
        while (*line) {
            char *eol = line;
            int n, k, j;
            while (*eol && *eol != '\r' && *eol != '\n') eol++;
            n = (int)(eol - line);
            for (k = 0; k + 15 <= n; k++) {
                int ok = 1;
                if (k > 0 && is_digit(line[k - 1])) continue;
                for (j = 0; j < 15; j++) if (!is_digit(line[k + j])) { ok = 0; break; }
                if (ok && (k + 15 == n || !is_digit(line[k + 15]))) {
                    memcpy(out, line + k, 15);
                    out[15] = 0;
                    return 0;
                }
            }
            line = eol;
            while (*line == '\r' || *line == '\n') line++;
        }
    }
    /* fallback: nv imei */
    if (nv_get("imei", out, outsz) == 0 && slen(out) == 15) return 0;
    return -1;
}

static int cpnv_write_item(int item, const void *data, int len);

int write_sn(const char *sn) {
    if (is_remo()) {
        /* REMO: board SN is nvro item 60 (MSN); zte_ufi nv_init reloads
         * remo_board_sn from it at boot, so update the item and runtime NV */
        u8 data[20];
        char chk[64];
        int n = (int)slen(sn);
        if (n > (int)sizeof(data)) return -1;
        for (n = 0; n < (int)sizeof(data); n++) data[n] = 0;
        for (n = 0; sn[n]; n++) data[n] = (u8)sn[n];
        if (cpnv_write_item(60, data, (int)sizeof(data)) != 0) return -1;
        nv_set_kv("remo_board_sn", sn);
        nv_set_kv("remo_sn", sn);
        nv_save();
        chk[0] = 0;
        if (read_sn(chk, (int)sizeof(chk)) != 0 || seq(chk, sn) != 0) return -1;
        return 0;
    }
    {
        char cmd[64];
        char out[1024];
        char chk[64];
        char *p = cmd, *res;
        p = append(p, "AT+BOARDNUM=\"");
        p = append(p, sn);
        p = append(p, "\"");
        *p = 0;
        if (at_request(cmd, out, (int)sizeof(out), CMD_TIMEOUT_SEC) < 0) return -1;
        res = out;
        if (sfind(res, "ERROR") >= 0) return -1;
        if (sfind(res, "OK") < 0) return -1;
        /* best-effort update runtime nv sn so web/status shows new value without reboot */
        nv_set_kv("sn", sn);
        nv_save();
        chk[0] = 0;
        if (read_sn(chk, (int)sizeof(chk)) != 0 || seq(chk, sn) != 0) return -1;
        return 0;
    }
}

static int remount_nvrofs(const char *mode) {
    char *argv[6];
    argv[0] = "/bin/mount"; argv[1] = "-o"; argv[2] = (char *)mode;
    argv[3] = "/mnt/nvrofs"; argv[4] = 0;
    return run_simple(argv);
}

static int open_cpnv(void) {
    int fd = sys_open("/dev/cpnv", O_RDWR);
    if (fd >= 0) return fd;
    /* fallback: parse /proc/devices for cpnv major */
    {
        char buf[2048];
        int fd2 = sys_open("/proc/devices", 0);
        long n;
        int in_char = 0;
        long i = 0;
        if (fd2 < 0) return -1;
        n = sys_read(fd2, buf, sizeof(buf) - 1);
        sys_close(fd2);
        if (n <= 0) return -1;
        buf[n] = 0;
        while (i < n) {
            long ls = i, le, q, ns, nl;
            while (i < n && buf[i] != '\n') i++;
            le = i; if (i < n) i++;
            if (le - ls >= 9 && buf[ls] == 'C' && buf[ls+1] == 'h') { in_char = 1; continue; }
            if (!in_char) continue;
            q = ls;
            while (q < le && (buf[q] == ' ' || buf[q] == '\t')) q++;
            {
                int maj = 0, any = 0;
                while (q < le && is_digit(buf[q])) { maj = maj * 10 + (buf[q] - '0'); q++; any = 1; }
                if (!any) continue;
                while (q < le && (buf[q] == ' ' || buf[q] == '\t')) q++;
                ns = q;
                while (q < le && buf[q] != ' ' && buf[q] != '\t') q++;
                nl = q - ns;
                if (nl == 4 && buf[ns]=='c' && buf[ns+1]=='p' && buf[ns+2]=='n' && buf[ns+3]=='v') {
                    sys_mknod("/dev/cpnv", 0020666, (unsigned)((maj << 8) | 0));
                    return sys_open("/dev/cpnv", O_RDWR);
                }
            }
        }
    }
    return -1;
}

/* cpnv_NvItemWriteNvro: write nvro item (id == offset in nvroall.bin), then flush */
static int cpnv_write_item(int item, const void *data, int len) {
    u8 pkt[128];
    u32 *w;
    int fd, i;
    long n, fl;
    if (len < 0 || len > (int)sizeof(pkt) - 12) return -1;
    remount_nvrofs("remount,rw");
    fd = open_cpnv();
    if (fd < 0) { remount_nvrofs("remount,ro"); return -1; }
    for (i = 0; i < (int)sizeof(pkt); i++) pkt[i] = 0;
    w = (u32 *)pkt;
    w[0] = 0x13;    /* cpnv_NvItemWriteNvro (same as amt_nvro_write) */
    w[1] = (u32)item;
    w[2] = (u32)len;
    for (i = 0; i < len; i++) pkt[12 + i] = ((const u8 *)data)[i];
    n = sys_write(fd, pkt, sizeof(pkt));
    fl = sys_ioctl(fd, 0x2001, 0);
    sys_close(fd);
    remount_nvrofs("remount,ro");
    if (n != (long)sizeof(pkt)) return -1;
    return (fl >= 0) ? 0 : -1;
}

int write_imei(const char *imei) {
    u8 bcd[8];
    int i;
    for (i = 0; i < 7; i++)
        bcd[i] = (u8)(((imei[2 * i + 1] - '0') << 4) | (imei[2 * i] - '0'));
    bcd[7] = (u8)(0xF0 | (imei[14] - '0'));
    if (cpnv_write_item(0, bcd, 8) != 0) return -1;
    if (is_remo()) {
        /* keep NV imei in sync so status/stock API see the new value before reboot */
        char chk[32];
        nv_set_kv("imei", imei);
        nv_save();
        chk[0] = 0;
        if (nv_get("imei", chk, (int)sizeof(chk)) != 0) return -1;
        trim_ws(chk);
        if (seq(chk, imei) != 0) return -1;
    }
    return 0;
}
