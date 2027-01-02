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

/* Auto update (OTA) for the z39webd / web payload bundle.
 *
 * Flow (the daemon never overwrites its own running binary):
 *   1. fetch the repository `version` file (first line = version, an optional
 *      later line = ota.sh URL);
 *   2. when the remote version is newer than Z39_VERSION and an update link is
 *      present, download that update script (ota.sh) to /etc_rw/ota.sh;
 *   3. run ota.sh as a detached child process (the script itself downloads the
 *      new payload with wget/curl or `z39webd --fetch`, replaces the files,
 *      stops this daemon and starts the new one).
 *
 * Network transport: /bin/wget or /usr/bin/curl is used when present (http and
 * https); otherwise a small built-in plain-HTTP/1.0 client (with UDP DNS
 * lookup) is used, so http:// update sources work on firmware without wget.
 * https:// update sources on such firmware fail with https_requires_wget.
 *
 * Configuration (optional, /etc_rw/z39_update.conf, key=value lines):
 *   url=<version-file-url>   override the default version URL
 *   repo=<repo-base-url>     passed as $4 to ota.sh (release download base)
 *   auto=1|0                 automatic background update check (default 1)
 *   delay=<seconds>          first check delay after boot (default 60)
 *   interval=<seconds>       interval between automatic checks (default 21600)
 * Runtime state lives in /tmp/z39_update.state; script output in
 * /tmp/z39_ota.log; ota.sh writes /tmp/z39_ota.result (ok / fail:...). */

#define SYS_chmod   15
#define SYS_lseek   19
#define SYS_access  33
#define SYS_setsid  66
#define SYS_prctl   172
#define SYS_rt_sigprocmask 175
#define SYS_connect 283
#define SYS_send    289
#define PR_SET_NAME 15
#define SOCK_DGRAM  2
#define SO_RCVTIMEO 20
#define SO_SNDTIMEO 21
#define O_WRONLY_D  1
#define O_CREAT_D   64
#define O_TRUNC_D   512

#define UPD_CONF      "/etc_rw/z39_update.conf"
#define UPD_STATE     "/tmp/z39_update.state"
#define UPD_LOCK      "/tmp/z39_update.lock"
#define UPD_OTA       "/etc_rw/ota.sh"
#define UPD_OTA_TMP   "/etc_rw/ota.sh.tmp"
#define UPD_OTA_LOG   "/tmp/z39_ota.log"
#define UPD_OTA_RES   "/tmp/z39_ota.result"
#define UPD_DL_TMP    "/tmp/z39_upd.dl"

#define UPD_VER_MAX    4096
#define UPD_SCRIPT_MAX 65536
#define UPD_FETCH_MAX  (8 * 1024 * 1024)

#define UPD_ST_IDLE     "idle"
#define UPD_ST_CHECK    "checking"
#define UPD_ST_UPTODATE "up_to_date"
#define UPD_ST_NOLINK   "no_link"
#define UPD_ST_STARTED  "started"
#define UPD_ST_DONE     "done"
#define UPD_ST_FAILED   "failed"

struct upd_host {
    char host[100];
    int port;
    char path[300];
};

static char g_dl_buf[UPD_SCRIPT_MAX + 16];
static char g_hdr[4096];
static u8 g_chunk[1024];
static char g_status_json[8192];
static int g_worker_lock_fd = -1;
static long g_next_update = 0;

/* ---------- tiny helpers ---------- */
static long upd_uptime(void) {
    char buf[64];
    long v = 0;
    char *p = buf;
    if (read_file_all("/proc/uptime", buf, (int)sizeof(buf)) <= 0) return 0;
    while (*p == ' ' || *p == '\t') p++;
    while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); p++; }
    return v;
}

static void upd_del(const char *path) {
    sc6(SYS_unlink, (long)path, 0, 0, 0, 0, 0);
}

static long upd_size(const char *path) {
    int fd = (int)sc6(SYS_open, (long)path, 0, 0, 0, 0, 0);
    long sz;
    if (fd < 0) return -1;
    sz = sc6(SYS_lseek, fd, 0, 2, 0, 0, 0);
    sys_close(fd);
    return sz;
}

static void upd_copy_line(char *dst, int dsz, const char *src) {
    int i = 0;
    if (dsz <= 0) return;
    while (src && *src && i < dsz - 1) {
        char c = *src++;
        if (c == '\r' || c == '\n' || c == '\0') continue;
        dst[i++] = c;
    }
    dst[i] = 0;
}

/* read key=value from a small conf/state file */
static int upd_kv(const char *path, const char *key, char *out, int outsz) {
    char buf[1024];
    char *p = buf;
    int klen = (int)slen(key);
    if (outsz > 0) out[0] = 0;
    if (read_file_all(path, buf, (int)sizeof(buf)) <= 0) return 0;
    while (*p) {
        char *eol = p;
        while (*eol && *eol != '\n') eol++;
        if (*p != '#' && (int)(eol - p) > klen && !memcmp(p, key, (unsigned)klen) && p[klen] == '=') {
            char *v = p + klen + 1;
            int i = 0;
            while (v < eol && i < outsz - 1) {
                if (*v != '\r') out[i++] = *v;
                v++;
            }
            out[i] = 0;
            trim_eol(out);
            return 1;
        }
        p = *eol ? eol + 1 : eol;
    }
    return 0;
}

static void upd_conf_url(char *out, int outsz) {
    if (!upd_kv(UPD_CONF, "url", out, outsz) || !out[0]) {
        upd_copy_line(out, outsz, Z39_UPDATE_VERSION_URL);
    }
}

static void upd_state_save(const char *state, const char *latest, const char *link, const char *msg) {
    char buf[768], tmp[360];
    char *p = buf;
    p = append(p, "state="); p = append(p, state ? state : UPD_ST_IDLE); *p++ = '\n';
    p = append(p, "latest="); upd_copy_line(tmp, (int)sizeof(tmp), latest); p = append(p, tmp); *p++ = '\n';
    p = append(p, "link="); upd_copy_line(tmp, (int)sizeof(tmp), link); p = append(p, tmp); *p++ = '\n';
    p = append(p, "message="); upd_copy_line(tmp, (int)sizeof(tmp), msg); p = append(p, tmp); *p++ = '\n';
    p = append(p, "ts="); p = append_int(p, (int)upd_uptime()); *p++ = '\n';
    *p = 0;
    write_file_all(UPD_STATE, buf, (int)(p - buf));
}

static const char *upd_err_text(int rc) {
    switch (rc) {
    case -2: return "unsupported_url";
    case -3: return "dns_failed";
    case -4: return "connect_failed";
    case -5: return "http_error";
    case -6: return "timeout";
    case -7: return "too_big";
    case -9: return "https_requires_wget";
    default: return "download_failed";
    }
}

/* ---------- version helpers ---------- */
static int upd_ver_cmp(const char *a, const char *b) {
    for (;;) {
        int x = 0, y = 0;
        while (*a && !is_digit(*a) && *a != '.') a++;
        while (*b && !is_digit(*b) && *b != '.') b++;
        while (*a && is_digit(*a)) { x = x * 10 + (*a - '0'); a++; }
        while (*b && is_digit(*b)) { y = y * 10 + (*b - '0'); b++; }
        if (x != y) return x < y ? -1 : 1;
        while (*a == '.') a++;
        while (*b == '.') b++;
        if (!*a && !*b) return 0;
        if (!*a) {
            while (*b) { if (*b >= '1' && *b <= '9') return -1; b++; }
            return 0;
        }
        if (!*b) {
            while (*a) { if (*a >= '1' && *a <= '9') return 1; a++; }
            return 0;
        }
    }
}

/* first line = version (optional leading v), a later line = http(s) URL or
 * ota=/url=/link=<url> of the update script */
static int upd_parse_version_file(const char *txt, char *ver, int vsz, char *link, int lsz) {
    const char *p = txt;
    int i = 0;
    if (vsz > 0) ver[0] = 0;
    if (lsz > 0) link[0] = 0;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p == 'v' || *p == 'V') p++;
    while (*p && *p != '\r' && *p != '\n' && *p != ' ' && *p != '\t') {
        if (!(is_digit(*p) || *p == '.' || is_alnum(*p) || *p == '_' || *p == '-')) break;
        if (i < vsz - 1) ver[i++] = *p;
        p++;
    }
    ver[i] = 0;
    if (!ver[0]) return 0;
    while (*p) {
        while (*p == '\r' || *p == '\n' || *p == ' ' || *p == '\t') p++;
        if (!*p) break;
        if (sstarts(p, "ota=") || sstarts(p, "url=") || sstarts(p, "link=")) p += 4;
        if (sstarts(p, "http://") || sstarts(p, "https://")) {
            i = 0;
            while (*p && *p != '\r' && *p != '\n' && *p != ' ' && *p != '\t') {
                if (i < lsz - 1) link[i++] = *p;
                p++;
            }
            link[i] = 0;
            return 1;
        }
        while (*p && *p != '\n') p++;
    }
    return 1;
}

/* ---------- small HTTP client (plain http, UDP DNS) ---------- */
static u32 upd_parse_ipv4(const char *s) {
    int part[4];
    int n = 0, v = 0, any = 0, i;
    for (i = 0; i < 4; i++) part[i] = 0;
    while (*s) {
        if (is_digit(*s)) { v = v * 10 + (*s - '0'); any = 1; if (v > 255) return 0; s++; }
        else if (*s == '.') {
            if (!any || n >= 3) return 0;
            part[n++] = v; v = 0; any = 0; s++;
        } else return 0;
    }
    if (!any || n != 3) return 0;
    part[3] = v;
    return (u32)part[0] | ((u32)part[1] << 8) | ((u32)part[2] << 16) | ((u32)part[3] << 24);
}

static void upd_read_dns_server(char *out, int outsz) {
    static const char *files[2] = { "/etc/resolv.conf", "/etc/rw/resolv.conf" };
    char buf[256];
    int f;
    for (f = 0; f < 2; f++) {
        char *p;
        if (read_file_all(files[f], buf, (int)sizeof(buf)) <= 0) continue;
        p = buf;
        while (*p) {
            while (*p == ' ' || *p == '\t') p++;
            if (sstarts(p, "nameserver") && (p[10] == ' ' || p[10] == '\t')) {
                p += 10;
                while (*p == ' ' || *p == '\t') p++;
                {
                    int i = 0;
                    while (*p && *p != '\r' && *p != '\n' && *p != ' ' && *p != '\t' && i < outsz - 1) out[i++] = *p++;
                    out[i] = 0;
                }
                if (out[0]) return;
            }
            while (*p && *p != '\n') p++;
            if (*p) p++;
        }
    }
    upd_copy_line(out, outsz, "8.8.8.8");
}

static const u8 *upd_dns_skip(const u8 *p, const u8 *end) {
    int guard = 0;
    while (p < end && guard++ < 128) {
        if (*p == 0) return p + 1;
        if ((*p & 0xC0) == 0xC0) return p + 2;
        p += 1 + *p;
    }
    return p;
}

static int upd_dns_resolve(const char *host, u32 *out_ip) {
    u8 q[300], resp[512];
    char ns[32];
    int qn = 0, l, i, fd;
    struct sockaddr_in sa;
    struct { long tv_sec; long tv_usec; } tv;
    long r;
    u32 nsip;
    int qd, an;
    const u8 *p, *end;

    if (slen(host) > 250) return 0;
    upd_read_dns_server(ns, (int)sizeof(ns));
    nsip = upd_parse_ipv4(ns);
    if (!nsip) return 0;

    q[qn++] = 0x39; q[qn++] = 0x01;       /* id */
    q[qn++] = 0x01; q[qn++] = 0x00;       /* RD */
    q[qn++] = 0; q[qn++] = 1;             /* qdcount */
    q[qn++] = 0; q[qn++] = 0; q[qn++] = 0; q[qn++] = 0; q[qn++] = 0; q[qn++] = 0;
    {
        const char *h = host;
        while (*h) {
            const char *dot = h;
            while (*dot && *dot != '.') dot++;
            l = (int)(dot - h);
            if (l <= 0 || l > 63 || qn + l + 1 >= (int)sizeof(q) - 6) return 0;
            q[qn++] = (u8)l;
            for (i = 0; i < l; i++) q[qn++] = (u8)h[i];
            h = *dot ? dot + 1 : dot;
        }
    }
    q[qn++] = 0;
    q[qn++] = 0; q[qn++] = 1;             /* QTYPE A */
    q[qn++] = 0; q[qn++] = 1;             /* QCLASS IN */

    fd = (int)sc6(SYS_socket, AF_INET, SOCK_DGRAM, 0, 0, 0, 0);
    if (fd < 0) return 0;
    tv.tv_sec = 3; tv.tv_usec = 0;
    sc6(SYS_setsockopt, fd, 1, SO_RCVTIMEO, (long)&tv, sizeof(tv), 0);
    memset(&sa, 0, sizeof(sa));
    sa.family = AF_INET;
    sa.port = htons16(53);
    sa.addr = nsip;
    if (sc6(SYS_connect, fd, (long)&sa, sizeof(sa), 0, 0, 0) < 0) { sys_close(fd); return 0; }
    if (sc6(SYS_send, fd, (long)q, qn, 0, 0, 0) != qn) { sys_close(fd); return 0; }
    r = sc6(SYS_recv, fd, (long)resp, (long)sizeof(resp), 0, 0, 0);
    sys_close(fd);
    if (r < 12 || resp[0] != 0x39 || resp[1] != 0x01) return 0;
    qd = ((int)resp[4] << 8) | resp[5];
    an = ((int)resp[6] << 8) | resp[7];
    p = resp + 12;
    end = resp + r;
    for (i = 0; i < qd && p < end; i++) {
        p = upd_dns_skip(p, end);
        if (p + 4 > end) return 0;
        p += 4;
    }
    for (i = 0; i < an && p < end; i++) {
        int type, rdlen;
        p = upd_dns_skip(p, end);
        if (p + 10 > end) return 0;
        type = ((int)p[0] << 8) | p[1];
        rdlen = ((int)p[8] << 8) | p[9];
        p += 10;
        if (p + rdlen > end) return 0;
        if (type == 1 && rdlen == 4) {
            *out_ip = (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
            return 1;
        }
        p += rdlen;
    }
    return 0;
}

static int upd_split_url(const char *url, struct upd_host *u) {
    const char *p;
    int i = 0;
    u->host[0] = 0; u->path[0] = 0; u->port = 80;
    if (!sstarts(url, "http://")) return 0;
    p = url + 7;
    while (*p && *p != '/' && *p != ':' && i < (int)sizeof(u->host) - 1) u->host[i++] = *p++;
    u->host[i] = 0;
    if (!u->host[0]) return 0;
    if (*p == ':') {
        int pv = 0;
        p++;
        if (!is_digit(*p)) return 0;
        while (is_digit(*p)) { pv = pv * 10 + (*p - '0'); p++; if (pv > 65535) return 0; }
        if (pv <= 0) return 0;
        u->port = pv;
    }
    if (*p == '/') {
        i = 0;
        while (*p && i < (int)sizeof(u->path) - 1) u->path[i++] = *p++;
        u->path[i] = 0;
    } else if (!*p) {
        u->path[0] = '/'; u->path[1] = 0;
    } else return 0;
    return 1;
}

static int upd_http_write_all(int fd, const char *buf, int len) {
    int off = 0;
    while (off < len) {
        long n = sys_write(fd, buf + off, (unsigned)(len - off));
        if (n <= 0) return -1;
        off += (int)n;
    }
    return 0;
}

static int upd_builtin_get(const char *url, const char *dest, long maxbytes) {
    char cur[420];
    int redirs;
    upd_copy_line(cur, (int)sizeof(cur), url);
    for (redirs = 0; redirs < 4; redirs++) {
        struct upd_host u;
        u32 ip;
        int fd, ofd, got, hlen = -1, i, code, total;
        char req[420], loc[340];
        char *p;
        struct sockaddr_in sa;
        struct { long tv_sec; long tv_usec; } tv;
        int sendlen;

        if (!sstarts(cur, "http://")) {
            return sstarts(cur, "https://") ? -9 : -2;
        }
        if (!upd_split_url(cur, &u)) return -2;
        ip = upd_parse_ipv4(u.host);
        if (!ip) {
            if (!upd_dns_resolve(u.host, &ip)) return -3;
        }
        fd = (int)sc6(SYS_socket, AF_INET, SOCK_STREAM, 0, 0, 0, 0);
        if (fd < 0) return -4;
        tv.tv_sec = 8; tv.tv_usec = 0;
        sc6(SYS_setsockopt, fd, 1, SO_RCVTIMEO, (long)&tv, sizeof(tv), 0);
        sc6(SYS_setsockopt, fd, 1, SO_SNDTIMEO, (long)&tv, sizeof(tv), 0);
        memset(&sa, 0, sizeof(sa));
        sa.family = AF_INET;
        sa.port = htons16((u16)u.port);
        sa.addr = ip;
        if (sc6(SYS_connect, fd, (long)&sa, sizeof(sa), 0, 0, 0) < 0) { sys_close(fd); return -4; }

        p = req;
        p = append(p, "GET ");
        p = append(p, u.path);
        p = append(p, " HTTP/1.0\r\nHost: ");
        p = append(p, u.host);
        if (u.port != 80) { *p++ = ':'; p = append_int(p, u.port); }
        p = append(p, "\r\nUser-Agent: z39webd/" Z39_VERSION "\r\nConnection: close\r\n\r\n");
        *p = 0;
        sendlen = (int)(p - req);
        {
            int off = 0;
            while (off < sendlen) {
                long n = sc6(SYS_send, fd, (long)(req + off), sendlen - off, 0, 0, 0);
                if (n <= 0) { sys_close(fd); return -4; }
                off += (int)n;
            }
        }

        got = 0;
        while (got < (int)sizeof(g_hdr) - 1) {
            long r = sc6(SYS_recv, fd, (long)(g_hdr + got), (long)sizeof(g_hdr) - 1 - got, 0, 0, 0);
            int start;
            if (r <= 0) break;
            got += (int)r;
            g_hdr[got] = 0;
            start = got - (int)r - 3;
            if (start < 0) start = 0;
            for (i = start; i + 3 < got; i++) {
                if (g_hdr[i] == '\r' && g_hdr[i + 1] == '\n' && g_hdr[i + 2] == '\r' && g_hdr[i + 3] == '\n') {
                    hlen = i + 4;
                    break;
                }
            }
            if (hlen >= 0) break;
        }
        if (hlen < 0) { sys_close(fd); return -6; }

        /* status code */
        code = 0;
        if (sstarts(g_hdr, "HTTP/")) {
            char *sp = g_hdr;
            while (*sp && *sp != ' ') sp++;
            while (*sp == ' ') sp++;
            while (is_digit(*sp)) { code = code * 10 + (*sp - '0'); sp++; }
        }
        /* Location header */
        loc[0] = 0;
        i = 0;
        while (i < hlen) {
            int eol = i;
            while (eol < hlen && g_hdr[eol] != '\n') eol++;
            if ((eol - i) > 10 && !strncasecmp_ascii(g_hdr + i, "location:", 9)) {
                int v = i + 9, k = 0;
                while (v < eol && (g_hdr[v] == ' ' || g_hdr[v] == '\t')) v++;
                while (v < eol && g_hdr[v] != '\r' && g_hdr[v] != '\n' && k < (int)sizeof(loc) - 1) loc[k++] = g_hdr[v++];
                loc[k] = 0;
                break;
            }
            i = eol + 1;
        }

        if (code >= 300 && code < 400 && loc[0]) {
            sys_close(fd);
            if (sstarts(loc, "http://") || sstarts(loc, "https://")) {
                upd_copy_line(cur, (int)sizeof(cur), loc);
            } else if (loc[0] == '/') {
                char *np = cur;
                np = append(np, "http://");
                np = append(np, u.host);
                if (u.port != 80) { *np++ = ':'; np = append_int(np, u.port); }
                np = append(np, loc);
                *np = 0;
            } else {
                return -5;
            }
            continue;
        }
        if (code != 200) { sys_close(fd); return -5; }

        ofd = (int)sc6(SYS_open, (long)dest, O_WRONLY_D | O_CREAT_D | O_TRUNC_D, 0644, 0, 0, 0);
        if (ofd < 0) { sys_close(fd); return -1; }
        total = 0;
        if (got > hlen) {
            int blen = got - hlen;
            total = blen;
            if (upd_http_write_all(ofd, g_hdr + hlen, blen) != 0) {
                sys_close(ofd); sys_close(fd); upd_del(dest); return -1;
            }
        }
        for (;;) {
            long r = sc6(SYS_recv, fd, (long)g_chunk, (long)sizeof(g_chunk), 0, 0, 0);
            if (r == 0) break;
            if (r < 0) { sys_close(ofd); sys_close(fd); upd_del(dest); return -6; }
            total += (int)r;
            if ((long)total > maxbytes) { sys_close(ofd); sys_close(fd); upd_del(dest); return -7; }
            if (upd_http_write_all(ofd, (const char *)g_chunk, (int)r) != 0) {
                sys_close(ofd); sys_close(fd); upd_del(dest); return -1;
            }
        }
        sys_close(ofd);
        sys_close(fd);
        return 0;
    }
    return -5;
}

static int upd_find_downloader(char *out, int outsz) {
    static const char *wp[] = { "/bin/wget", "/usr/bin/wget", "/sbin/wget", "/usr/sbin/wget", "/mnt/userdata/bin/wget", "/mnt/oem/bin/wget", 0 };
    static const char *cp[] = { "/bin/curl", "/usr/bin/curl", "/mnt/userdata/bin/curl", 0 };
    int i;
    for (i = 0; wp[i]; i++) {
        if (sc6(SYS_access, (long)wp[i], 1, 0, 0, 0, 0) == 0) { upd_copy_line(out, outsz, wp[i]); return 1; }
    }
    for (i = 0; cp[i]; i++) {
        if (sc6(SYS_access, (long)cp[i], 1, 0, 0, 0, 0) == 0) { upd_copy_line(out, outsz, cp[i]); return 2; }
    }
    return 0;
}

static int upd_ext_download(const char *bin, int is_curl, const char *url, const char *dest) {
    char *argv[12];
    char out[64];
    int n = 0, trunc = 0, timedout = 0;
    upd_del(dest);
    argv[n++] = (char *)bin;
    if (is_curl) {
        argv[n++] = "-fsSL"; argv[n++] = "--max-time"; argv[n++] = "25"; argv[n++] = "-o"; argv[n++] = (char *)dest;
    } else {
        argv[n++] = "-q"; argv[n++] = "-T"; argv[n++] = "25"; argv[n++] = "-O"; argv[n++] = (char *)dest;
    }
    argv[n++] = (char *)url;
    argv[n] = 0;
    run_capture_timed(argv, out, (int)sizeof(out), 30, &trunc, &timedout, -1);
    if (timedout) { upd_del(dest); return -6; }
    if (upd_size(dest) <= 0) { upd_del(dest); return -5; }
    return 0;
}

/* returns 0 when dest was written; negative upd_err_text() code otherwise */
static int upd_download(const char *url, const char *dest, long maxbytes) {
    char bin[80];
    int kind = upd_find_downloader(bin, (int)sizeof(bin));
    upd_del(dest);
    if (kind) {
        int r = upd_ext_download(bin, kind == 2, url, dest);
        if (r == 0) return 0;
        if (!sstarts(url, "http://")) return r;
        upd_del(dest);
    }
    if (sstarts(url, "http://")) return upd_builtin_get(url, dest, maxbytes);
    if (sstarts(url, "https://")) return -9;
    return -2;
}

/* ---------- worker (runs in a forked child, holds /tmp/z39_update.lock) ---------- */
static void upd_close_fds_except(int keep) {
    int fd;
    for (fd = 3; fd < 64; fd++) {
        if (fd != keep) sys_close(fd);
    }
}

static long upd_spawn_ota(const char *newv, const char *cur, const char *vurl, const char *repo) {
    long pid = sc6(SYS_fork, 0, 0, 0, 0, 0, 0);
    if (pid != 0) return pid;
    {
        char *argv[9];
        char *envp[4];
        int n = 0, fd;
        sc6(SYS_setsid, 0, 0, 0, 0, 0, 0);
        fd = (int)sc6(SYS_open, (long)"/dev/null", 0, 0, 0, 0, 0);
        if (fd >= 0) {
            sc6(SYS_dup2, fd, 0, 0, 0, 0, 0);
            if (fd > 2) sys_close(fd);
        }
        fd = (int)sc6(SYS_open, (long)UPD_OTA_LOG, O_WRONLY_D | O_CREAT_D | O_TRUNC_D, 0644, 0, 0, 0);
        if (fd >= 0) {
            sc6(SYS_dup2, fd, 1, 0, 0, 0, 0);
            sc6(SYS_dup2, fd, 2, 0, 0, 0, 0);
            if (fd > 2) sys_close(fd);
        }
        /* Keep only stdio. Do NOT hand the update lock fd to ota.sh: the script
         * spawns the restarted z39webd, which would inherit the fd and hold the
         * flock forever, making every later /update/check return busy until
         * reboot. The worker process keeps its own copy of the lock fd until it
         * has written the final state. */
        g_worker_lock_fd = -1;
        upd_close_fds_except(-1);
        argv[n++] = "/bin/sh";
        argv[n++] = UPD_OTA;
        argv[n++] = (char *)newv;
        argv[n++] = (char *)cur;
        argv[n++] = (char *)vurl;
        if (repo && repo[0]) argv[n++] = (char *)repo;
        argv[n] = 0;
        envp[0] = "PATH=/bin:/sbin:/usr/bin:/usr/sbin";
        envp[1] = "HOME=/";
        envp[2] = 0;
        sc6(SYS_execve, (long)argv[0], (long)argv, (long)envp, 0, 0, 0);
        sys_exit(127);
    }
    return pid;
}

static void upd_worker(void) {
    char url[384], latest[64], link[340], repo[360], res[200];
    char cur[48];
    int rc, n;
    long pid;
    long waited;
    {
        /* ota.sh stops the daemon with `killall z39webd`; the worker process keeps
         * the daemon's argv, so ignore TERM/INT/HUP to keep waiting for the script
         * result and record the final state (done/failed). */
        u32 mask[2];
        mask[0] = 1u | 2u | 4u | (1u << 14);
        mask[1] = 0;
        sc6(SYS_rt_sigprocmask, 0, (long)mask, 0, 8, 0, 0);
    }
    sc6(SYS_prctl, PR_SET_NAME, (long)"z39upd", 0, 0, 0, 0);
    upd_copy_line(cur, (int)sizeof(cur), Z39_VERSION);
    upd_conf_url(url, (int)sizeof(url));
    repo[0] = 0;
    upd_kv(UPD_CONF, "repo", repo, (int)sizeof(repo));

    upd_state_save(UPD_ST_CHECK, "", "", "");
    upd_del(UPD_OTA_RES);
    upd_del(UPD_OTA_LOG);

    rc = upd_download(url, UPD_DL_TMP, UPD_VER_MAX);
    if (rc != 0) {
        upd_state_save(UPD_ST_FAILED, "", "", upd_err_text(rc));
        upd_del(UPD_DL_TMP);
        return;
    }
    n = read_file_all(UPD_DL_TMP, g_dl_buf, UPD_VER_MAX);
    upd_del(UPD_DL_TMP);
    if (n <= 0) { upd_state_save(UPD_ST_FAILED, "", "", "empty_version_file"); return; }
    if (!upd_parse_version_file(g_dl_buf, latest, (int)sizeof(latest), link, (int)sizeof(link))) {
        upd_state_save(UPD_ST_FAILED, "", "", "invalid_version_file");
        return;
    }
    if (upd_ver_cmp(latest, cur) <= 0) {
        upd_state_save(UPD_ST_UPTODATE, latest, link, "");
        return;
    }
    if (!link[0]) {
        upd_state_save(UPD_ST_NOLINK, latest, "", "missing_update_link");
        return;
    }

    rc = upd_download(link, UPD_DL_TMP, UPD_SCRIPT_MAX);
    if (rc != 0) {
        upd_state_save(UPD_ST_FAILED, latest, link, upd_err_text(rc));
        upd_del(UPD_DL_TMP);
        return;
    }
    n = read_file_all(UPD_DL_TMP, g_dl_buf, UPD_SCRIPT_MAX);
    upd_del(UPD_DL_TMP);
    if (n < 8 || g_dl_buf[0] != '#') {
        upd_state_save(UPD_ST_FAILED, latest, link, "invalid_update_script");
        return;
    }
    if (write_file_all(UPD_OTA_TMP, g_dl_buf, n) != 0) {
        upd_state_save(UPD_ST_FAILED, latest, link, "write_script_failed");
        return;
    }
    sc6(SYS_chmod, (long)UPD_OTA_TMP, 0755, 0, 0, 0, 0);
    sc6(SYS_rename, (long)UPD_OTA_TMP, (long)UPD_OTA, 0, 0, 0, 0);

    upd_state_save(UPD_ST_STARTED, latest, link, "ota.sh started");
    pid = upd_spawn_ota(latest, cur, url, repo);
    if (pid <= 0) {
        upd_state_save(UPD_ST_FAILED, latest, link, "spawn_failed");
        return;
    }
    waited = 0;
    for (;;) {
        int st = 0;
        long r = sc6(SYS_wait4, pid, (long)&st, 1, 0, 0, 0);
        if (r == pid) break;
        if (waited >= 300000) break;
        sys_sleep_ms(200);
        waited += 200;
    }
    res[0] = 0;
    if (read_file_all(UPD_OTA_RES, res, (int)sizeof(res)) > 0) trim_eol(res);
    if (sstarts(res, "ok")) {
        upd_state_save(UPD_ST_DONE, latest, link, "updated");
    } else if (res[0]) {
        upd_state_save(UPD_ST_FAILED, latest, link, res);
    } else {
        upd_state_save(UPD_ST_FAILED, latest, link, "ota_no_result");
    }
}

/* ---------- public API ---------- */
int update_trigger_check(void) {
    int lfd, pid;
    lfd = (int)sc6(SYS_open, (long)UPD_LOCK, 2 | O_CREAT_D, 0666, 0, 0, 0);
    if (lfd < 0) return -1;
    if (sys_flock(lfd, LOCK_EX | LOCK_NB) != 0) { sys_close(lfd); return -2; }
    upd_state_save(UPD_ST_CHECK, "", "", "");
    g_worker_lock_fd = lfd;
    pid = (int)sc6(SYS_fork, 0, 0, 0, 0, 0, 0);
    if (pid == 0) {
        upd_close_fds_except(lfd);
        upd_worker();
        sys_exit(0);
    }
    g_worker_lock_fd = -1;
    sys_close(lfd);
    if (pid < 0) return -1;
    return 0;
}

void update_tick(void) {
    char v[24];
    long up;
    int auto_en = 1, interval = 21600, delay = 60, r;
    if (upd_kv(UPD_CONF, "auto", v, (int)sizeof(v))) auto_en = (v[0] == '1');
    if (upd_kv(UPD_CONF, "interval", v, (int)sizeof(v))) {
        long x = parse_dec(v);
        if (x >= 30) interval = (int)x;
    }
    if (upd_kv(UPD_CONF, "delay", v, (int)sizeof(v))) {
        long x = parse_dec(v);
        if (x >= 0 && x <= 86400) delay = (int)x;
    }
    if (!auto_en) { g_next_update = 0; return; }
    up = upd_uptime();
    if (up <= 0) return;
    if (g_next_update == 0) { g_next_update = up + delay; return; }
    if (up < g_next_update) return;
    r = update_trigger_check();
    if (r == 0) g_next_update = up + interval;
    else if (r == -2) g_next_update = up + 30;
    else g_next_update = up + 60;
}

const char *update_status_json(void) {
    char state[24], latest[80], link[340], msg[220], res[220], url[384], client[80];
    char *jp = g_status_json;
    char logbuf[1024];
    long lsz;
    int auto_en = 1, interval = 21600, delay = 60;
    char v[24], bin[96];
    int dlkind, rd;

    state[0] = latest[0] = link[0] = msg[0] = res[0] = 0;
    upd_kv(UPD_STATE, "state", state, (int)sizeof(state));
    upd_kv(UPD_STATE, "latest", latest, (int)sizeof(latest));
    upd_kv(UPD_STATE, "link", link, (int)sizeof(link));
    upd_kv(UPD_STATE, "message", msg, (int)sizeof(msg));
    if (read_file_all(UPD_OTA_RES, res, (int)sizeof(res)) > 0) trim_eol(res);
    if (!state[0]) upd_copy_line(state, (int)sizeof(state), UPD_ST_IDLE);
    upd_conf_url(url, (int)sizeof(url));
    if (upd_kv(UPD_CONF, "auto", v, (int)sizeof(v))) auto_en = (v[0] == '1');
    if (upd_kv(UPD_CONF, "interval", v, (int)sizeof(v))) { long x = parse_dec(v); if (x >= 30) interval = (int)x; }
    if (upd_kv(UPD_CONF, "delay", v, (int)sizeof(v))) { long x = parse_dec(v); if (x >= 0 && x <= 86400) delay = (int)x; }
    dlkind = upd_find_downloader(bin, (int)sizeof(bin));
    if (dlkind) upd_copy_line(client, (int)sizeof(client), bin);
    else upd_copy_line(client, (int)sizeof(client), "builtin-http");

    logbuf[0] = 0;
    lsz = upd_size(UPD_OTA_LOG);
    if (lsz > 0) {
        int offset = 0;
        int fd = (int)sc6(SYS_open, (long)UPD_OTA_LOG, 0, 0, 0, 0, 0);
        if (fd >= 0) {
            if (lsz > (long)sizeof(logbuf) - 1) offset = (int)(lsz - (sizeof(logbuf) - 1));
            if (sc6(SYS_lseek, fd, offset, 0, 0, 0, 0) >= 0 || offset == 0) {
                rd = (int)sys_read(fd, logbuf, (unsigned)(sizeof(logbuf) - 1));
                if (rd > 0) logbuf[rd] = 0; else logbuf[0] = 0;
            }
            sys_close(fd);
        }
    }

    jp = append(jp, "{\"result\":\"success\",\"current\":\""); jp = append(jp, Z39_VERSION);
    jp = append(jp, "\",\"latest\":\""); jp = append_json_esc(jp, latest);
    jp = append(jp, "\",\"link\":\""); jp = append_json_esc(jp, link);
    jp = append(jp, "\",\"state\":\""); jp = append_json_esc(jp, state);
    jp = append(jp, "\",\"message\":\""); jp = append_json_esc(jp, msg);
    jp = append(jp, "\",\"ota_result\":\""); jp = append_json_esc(jp, res);
    jp = append(jp, "\",\"url\":\""); jp = append_json_esc(jp, url);
    jp = append(jp, "\",\"client\":\""); jp = append_json_esc(jp, client);
    jp = append(jp, "\",\"auto\":"); jp = append(jp, auto_en ? "true" : "false");
    jp = append(jp, ",\"interval\":"); jp = append_int(jp, interval);
    jp = append(jp, ",\"delay\":"); jp = append_int(jp, delay);
    jp = append(jp, ",\"log\":\""); jp = append_json_esc(jp, logbuf);
    jp = append(jp, "\"}");
    *jp = 0;
    return g_status_json;
}

/* `z39webd --fetch <url> <outfile>`: download helper for ota.sh on firmware
 * without wget/curl (plain http); returns 0 on success. */
int update_cli_fetch(const char *url, const char *dest) {
    int rc = upd_download(url, dest, UPD_FETCH_MAX);
    if (rc != 0) {
        char b[160], *p = b;
        p = append(p, "z39webd --fetch failed: ");
        p = append(p, upd_err_text(rc));
        p = append(p, "\n");
        *p = 0;
        logmsg(b);
        upd_del(dest);
        return 1;
    }
    return 0;
}
