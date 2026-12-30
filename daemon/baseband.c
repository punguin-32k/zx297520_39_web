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

/* NV first, AT fallback (REMO stores identifiers in NV; standard ZTE uses AT) */
int read_mac(int idx, char *out, int outsz) {
    static const char *const wifi_keys[] = { "remo_wifi_mac", "wifi_mac", "m_wifi_mac", 0 };
    static const char *const lan_keys[] = { "remo_lan_mac", "remo_wired_mac", "remo_eth_mac", "remo_mac", "lan_mac", "wired_mac", "eth_mac", "wan_mac", 0 };
    const char *const *keys = idx ? lan_keys : wifi_keys;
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

int write_mac(int idx, const char *mac) {
    char cmd[64];
    char out[1024], *p = cmd, *res;
    p = append(p, idx ? "AT+MAC2=" : "AT+MAC=");
    p = append(p, mac);
    *p = 0;
    if (at_request(cmd, out, (int)sizeof(out), CMD_TIMEOUT_SEC) < 0) return -1;
    res = out;
    if (sfind(res, "ERROR") >= 0) return -1;
    if (sfind(res, "OK") < 0) return -1;
    return 0;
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

int write_sn(const char *sn) {
    char cmd[64];
    char out[1024];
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
    {
        char nvarg[64];
        char *nargv[4];
        char *q = nvarg;
        q = append(q, "sn="); q = append(q, sn); *q = 0;
        nargv[0] = "/bin/nv"; nargv[1] = "set"; nargv[2] = nvarg; nargv[3] = 0;
        {
            char tmp[128];
            run_capture(nargv, tmp, (int)sizeof(tmp));
        }
    }
    return 0;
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

int write_imei(const char *imei) {
    u8 bcd[8];
    u8 pkt[128];
    u32 *w;
    int fd, i;
    long n, fl;
    for (i = 0; i < 7; i++)
        bcd[i] = (u8)(((imei[2 * i + 1] - '0') << 4) | (imei[2 * i] - '0'));
    bcd[7] = (u8)(0xF0 | (imei[14] - '0'));
    remount_nvrofs("remount,rw");
    fd = open_cpnv();
    if (fd < 0) { remount_nvrofs("remount,ro"); return -1; }
    for (i = 0; i < (int)sizeof(pkt); i++) pkt[i] = 0;
    w = (u32 *)pkt;
    w[0] = 0x13;    /* cpnv_NvItemWriteNvro (same as imeiwrite.c) */
    w[1] = 0;       /* item id 0 = IMEI */
    w[2] = 8;
    for (i = 0; i < 8; i++) pkt[12 + i] = bcd[i];
    n = sys_write(fd, pkt, sizeof(pkt));
    fl = sys_ioctl(fd, 0x2001, 0);
    sys_close(fd);
    remount_nvrofs("remount,ro");
    if (n != (long)sizeof(pkt)) return -1;
    return (fl >= 0) ? 0 : -1;
}
