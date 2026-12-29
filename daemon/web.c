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

/* static web file server on the z39webd listening port.
 * Root defaults to /etc_ro/z39_web (standalone frontend); -s/--s <dir> overrides it.
 * When the directory does not exist the port serves API/not_found only. */
static char g_web_root[192] = "/etc_ro/z39_web";

void web_set_root(const char *dir) {
    if (!dir || !*dir) return;
    if ((int)slen(dir) >= (int)sizeof(g_web_root)) return;
    memcpy(g_web_root, dir, slen(dir) + 1);
}

const char *web_get_root(void) {
    return g_web_root;
}

static int ext_is(const char *ext, const char *want) {
    int i = 0;
    while (ext[i] && want[i]) {
        char a = ext[i], b = want[i];
        if (a >= 'A' && a <= 'Z') a += 32;
        if (b >= 'A' && b <= 'Z') b += 32;
        if (a != b) return 0;
        i++;
    }
    return ext[i] == 0 && want[i] == 0;
}

static const char *mime_for(const char *path) {
    const char *dot = 0;
    const char *p = path;
    while (*p) { if (*p == '.') dot = p; p++; }
    if (!dot) return "application/octet-stream";
    if (ext_is(dot, ".html") || ext_is(dot, ".htm")) return "text/html; charset=utf-8";
    if (ext_is(dot, ".css")) return "text/css; charset=utf-8";
    if (ext_is(dot, ".js")) return "application/javascript; charset=utf-8";
    if (ext_is(dot, ".json")) return "application/json; charset=utf-8";
    if (ext_is(dot, ".svg")) return "image/svg+xml";
    if (ext_is(dot, ".png")) return "image/png";
    if (ext_is(dot, ".jpg") || ext_is(dot, ".jpeg")) return "image/jpeg";
    if (ext_is(dot, ".gif")) return "image/gif";
    if (ext_is(dot, ".ico")) return "image/x-icon";
    if (ext_is(dot, ".woff")) return "font/woff";
    if (ext_is(dot, ".woff2")) return "font/woff2";
    if (ext_is(dot, ".ttf")) return "font/ttf";
    if (ext_is(dot, ".txt")) return "text/plain; charset=utf-8";
    if (ext_is(dot, ".map")) return "application/json";
    return "application/octet-stream";
}

static int write_all(int fd, const char *p, unsigned n) {
    while (n > 0) {
        long w = sys_write(fd, p, n);
        if (w <= 0) return -1;
        p += w; n -= (unsigned)w;
    }
    return 0;
}

/* returns 1 if a file was served (headers + body for GET, headers only for HEAD),
 * 0 if the path is invalid or the file does not exist */
int web_serve_static(int fd, const char *path, int is_head) {
    static char fbuf[4096];
    static char sendbuf[512];
    char rel[256];
    char full[448];
    const char *p;
    const char *root;
    int n = 0, flen, ffd;
    char *h;
    const char *mime;

    if (!path || *path != '/') return 0;
    p = path + 1;
    while (*p && n < (int)sizeof(rel) - 12) {
        unsigned char c = (unsigned char)*p++;
        if (c == '%' && p[0] && p[1]) {
            int h1 = hex_val(p[0]), h2 = hex_val(p[1]);
            if (h1 >= 0 && h2 >= 0) { c = (unsigned char)((h1 << 4) | h2); p += 2; }
        }
        if (c == '\\' || c < 0x20) return 0;
        rel[n++] = (char)c;
    }
    if (*p) return 0;
    rel[n] = 0;
    if (sfind(rel, "..") >= 0) return 0;
    if (n == 0) {
        memcpy(rel, "index.html", 11);
    } else if (rel[n - 1] == '/') {
        if (n + 10 >= (int)sizeof(rel)) return 0;
        memcpy(rel + n, "index.html", 11);
    }

    root = g_web_root;
    flen = (int)slen(root);
    while (flen > 1 && root[flen - 1] == '/') flen--;
    if (flen + 1 + (int)slen(rel) >= (int)sizeof(full)) return 0;
    memcpy(full, root, (unsigned)flen);
    h = full + flen;
    *h++ = '/';
    memcpy(h, rel, slen(rel) + 1);

    ffd = sys_open(full, 0);
    if (ffd < 0) return 0;

    mime = mime_for(rel);
    h = sendbuf;
    h = append(h, "HTTP/1.1 200 OK\r\nContent-Type: ");
    h = append(h, mime);
    h = append(h, "\r\nCache-Control: no-cache\r\nAccess-Control-Allow-Origin: *\r\nConnection: close\r\n\r\n");
    write_all(fd, sendbuf, (unsigned)(h - sendbuf));

    if (!is_head) {
        for (;;) {
            long r = sys_read(ffd, fbuf, (unsigned)sizeof(fbuf));
            if (r <= 0) break;
            if (write_all(fd, fbuf, (unsigned)r) < 0) break;
        }
    }
    sys_close(ffd);
    return 1;
}
