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

long sc6(long n, long a, long b, long c, long d, long e, long f) {
    return syscall6(n, a, b, c, d, e, f);
}
void sys_exit(int c) { sc6(SYS_exit, c, 0, 0, 0, 0, 0); for (;;) {} }
int sys_open(const char *p, int flags) { return (int)sc6(SYS_open, (long)p, flags, 0, 0, 0, 0); }
int sys_close(int fd) { return (int)sc6(SYS_close, fd, 0, 0, 0, 0, 0); }
long sys_read(int fd, void *b, unsigned n) { return sc6(SYS_read, fd, (long)b, n, 0, 0, 0); }
long sys_write(int fd, const void *b, unsigned n) { return sc6(SYS_write, fd, (long)b, n, 0, 0, 0); }
int sys_ioctl(int fd, unsigned req, unsigned arg) { return (int)sc6(SYS_ioctl, fd, req, arg, 0, 0, 0); }
int sys_mknod(const char *p, unsigned mode, unsigned dev) { return (int)sc6(SYS_mknod, (long)p, mode, dev, 0, 0, 0); }
struct timeval { long tv_sec; long tv_usec; };
long sys_time(void) {
    struct timeval tv;
    tv.tv_sec = 0; tv.tv_usec = 0;
    if (sc6(SYS_gettimeofday, (long)&tv, 0, 0, 0, 0, 0) == 0) return tv.tv_sec;
    return 0;
}
struct timespec { long tv_sec; long tv_nsec; };
void sys_sleep_ms(int ms) {
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    sc6(SYS_nanosleep, (long)&ts, 0, 0, 0, 0, 0);
}
void sys_sleep1(void) { sys_sleep_ms(1000); }
void *memset(void *d, int c, unsigned n) { unsigned char *p = (unsigned char *)d; while (n--) *p++ = (unsigned char)c; return d; }
void *memcpy(void *d, const void *s, unsigned n) { unsigned char *p = (unsigned char *)d; const unsigned char *q = (const unsigned char *)s; while (n--) *p++ = *q++; return d; }
int memcmp(const void *a, const void *b, unsigned n) { const unsigned char *p = (const unsigned char *)a, *q = (const unsigned char *)b; while (n--) { if (*p != *q) return (int)*p - (int)*q; p++; q++; } return 0; }
unsigned slen(const char *s) { unsigned n = 0; while (s[n]) n++; return n; }
int seq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return (unsigned char)*a - (unsigned char)*b; }
int sstarts(const char *s, const char *p) { while (*p) { if (*s != *p) return 0; s++; p++; } return 1; }
int sfind(const char *s, const char *p) {
    unsigned i, j;
    for (i = 0; s[i]; i++) {
        for (j = 0; p[j] && s[i + j] == p[j]; j++) {}
        if (!p[j]) return (int)i;
    }
    return -1;
}
int is_digit(char c) { return c >= '0' && c <= '9'; }
char *append(char *p, const char *s) { while (*s) *p++ = *s++; return p; }
char *append_digits(char *p, const char *s, unsigned n) { while (n-- && *s) *p++ = *s++; return p; }
char *append_int(char *p, int v) {
    char tmp[12];
    int n = 0;
    if (v < 0) { *p++ = '-'; v = -v; }
    if (!v) tmp[n++] = '0';
    while (v > 0) { tmp[n++] = (char)('0' + v % 10); v /= 10; }
    while (n) *p++ = tmp[--n];
    return p;
}

void logmsg(const char *s) { sys_write(1, s, slen(s)); }
int sys_unlink(const char *p) { return (int)sc6(SYS_unlink, (long)p, 0, 0, 0, 0, 0); }
int sys_rename(const char *o, const char *n) { return (int)sc6(SYS_rename, (long)o, (long)n, 0, 0, 0, 0); }
int read_file_all(const char *path, char *buf, int maxn) {
    int fd, len = 0;
    if (maxn <= 1) return -1;
    fd = sys_open(path, 0);
    if (fd < 0) return -1;
    for (;;) {
        long n = sys_read(fd, buf + len, (unsigned)(maxn - 1 - len));
        if (n <= 0) break;
        len += (int)n;
        if (len >= maxn - 1) break;
    }
    sys_close(fd);
    buf[len] = 0;
    return len;
}

int write_file_all(const char *path, const char *data, int len) {
    int fd;
    long off = 0;
    fd = (int)sc6(SYS_open, (long)path, 1 | 64 | 512 /*O_WRONLY|O_CREAT|O_TRUNC*/, 0644, 0, 0, 0);
    if (fd < 0) return -1;
    while (off < len) {
        long n = sys_write(fd, data + off, (unsigned)(len - off));
        if (n <= 0) { sys_close(fd); return -1; }
        off += n;
    }
    sys_close(fd);
    return 0;
}

void trim_eol(char *s) {
    int n = (int)slen(s);
    while (n > 0 && (s[n-1] == '\n' || s[n-1] == '\r' || s[n-1] == ' ' || s[n-1] == '\t')) s[--n] = 0;
}
long parse_dec(const char *s) {
    long v = 0; int any = 0;
    while (*s == ' ' || *s == '\t') s++;
    while (is_digit(*s)) { v = v * 10 + (*s - '0'); s++; any = 1; }
    return any ? v : -1;
}
int sys_kill(int pid, int sig) { return (int)sc6(SYS_kill, pid, sig, 0, 0, 0, 0); }
int sys_flock(int fd, int op) { return (int)sc6(SYS_flock, fd, op, 0, 0, 0, 0); }
char *append_json_esc(char *p, const char *s) {
    static const char hx[] = "0123456789abcdef";
    while (*s) {
        unsigned char c = (unsigned char)*s++;
        if (c == '"') { *p++ = '\\'; *p++ = '"'; }
        else if (c == '\\') { *p++ = '\\'; *p++ = '\\'; }
        else if (c == '\n') { *p++ = '\\'; *p++ = 'n'; }
        else if (c == '\r') { *p++ = '\\'; *p++ = 'r'; }
        else if (c == '\t') { *p++ = '\\'; *p++ = 't'; }
        else if (c < 0x20) {
            *p++ = '\\'; *p++ = 'u'; *p++ = '0'; *p++ = '0';
            *p++ = hx[(c >> 4) & 0xf];
            *p++ = hx[c & 0xf];
        } else {
            *p++ = (char)c;
        }
    }
    return p;
}
int digits_only(const char *s, int minlen, int maxlen) {
    int n = 0;
    if (!s || !*s) return 0;
    while (*s) {
        if (!is_digit(*s)) return 0;
        n++; s++;
    }
    return n >= minlen && n <= maxlen;
}
int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}
int get_param(const char *src, const char *key, char *out, int outsz) {
    unsigned klen = slen(key);
    const char *p = src;
    while (p && *p) {
        const char *amp = p;
        while (*amp && *amp != '&') amp++;
        if ((unsigned)(amp - p) > klen && p[klen] == '=' && !memcmp(p, key, klen)) {
            const char *v = p + klen + 1;
            int n = 0;
            while (v < amp && n < outsz - 1) {
                char c = *v++;
                if (c == '+') c = ' ';
                else if (c == '%' && v + 1 < amp && hex_val(v[0]) >= 0 && hex_val(v[1]) >= 0) {
                    c = (char)((hex_val(v[0]) << 4) | hex_val(v[1]));
                    v += 2;
                }
                out[n++] = c;
            }
            out[n] = 0;
            return 0;
        }
        p = *amp ? amp + 1 : 0;
    }
    return -1;
}
int is_alnum(char c) {
    return is_digit(c) || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}
int all_digits_len(const char *s, int n) {
    int i;
    if ((int)slen(s) != n) return 0;
    for (i = 0; i < n; i++) if (!is_digit(s[i])) return 0;
    return 1;
}
int all_alnum_len(const char *s, int n) {
    int i;
    if ((int)slen(s) != n) return 0;
    for (i = 0; i < n; i++) if (!is_alnum(s[i])) return 0;
    return 1;
}
int write_sysfs_str(const char *path, const char *val) {
    int fd = (int)sc6(SYS_open, (long)path, 1 /*O_WRONLY*/, 0, 0, 0, 0);
    long w;
    if (fd < 0) return -1;
    w = sys_write(fd, val, slen(val));
    sys_close(fd);
    return w == (long)slen(val) ? 0 : -1;
}
int strncasecmp_ascii(const char *a, const char *b, int n) {
    int i;
    for (i = 0; i < n; i++) {
        char ca = a[i], cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca += 32;
        if (cb >= 'A' && cb <= 'Z') cb += 32;
        if (ca != cb) return (int)(ca - cb);
        if (!ca) return 0;
    }
    return 0;
}
