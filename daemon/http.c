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

/* ---------- tiny HTTP ---------- */

u16 htons16(u16 v) { return (u16)((v << 8) | (v >> 8)); }

static int send_all(int fd, const char *p, unsigned n) {
    while (n > 0) {
        long w = sys_write(fd, p, n);
        if (w <= 0) return -1;
        p += w; n -= (unsigned)w;
    }
    return 0;
}

void send_json(int fd, int code, const char *body) {
    char hdr[320];
    char *p = hdr;
    unsigned blen = slen(body);
    p = append(p, "HTTP/1.1 ");
    if (code == 200) p = append(p, "200 OK\r\n"); else p = append(p, "400 Bad Request\r\n");
    p = append(p, "Content-Type: application/json; charset=utf-8\r\n");
    p = append(p, "Access-Control-Allow-Origin: *\r\n");
    p = append(p, "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n");
    p = append(p, "Access-Control-Allow-Headers: Content-Type\r\n");
    p = append(p, "Cache-Control: no-store\r\n");
    p = append(p, "Connection: close\r\nContent-Length: ");
    {
        int i = 0; unsigned v = blen;
        char tmp[16];
        if (!v) tmp[i++] = '0';
        while (v) { tmp[i++] = (char)('0' + v % 10); v /= 10; }
        while (i) *p++ = tmp[--i];
    }
    p = append(p, "\r\n\r\n");
    send_all(fd, hdr, (unsigned)(p - hdr));
    send_all(fd, body, blen);
}

void send_binary(int fd, const char *ctype, const char *data, unsigned len) {
    char hdr[320];
    char *p = hdr;
    p = append(p, "HTTP/1.1 200 OK\r\nContent-Type: ");
    p = append(p, ctype);
    p = append(p, "\r\nAccess-Control-Allow-Origin: *\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: ");
    {
        int i = 0; unsigned v = len;
        char tmp[16];
        if (!v) tmp[i++] = '0';
        while (v) { tmp[i++] = (char)('0' + v % 10); v /= 10; }
        while (i) *p++ = tmp[--i];
    }
    p = append(p, "\r\n\r\n");
    send_all(fd, hdr, (unsigned)(p - hdr));
    if (len) send_all(fd, data, len);
}

void send_204(int fd) {
    const char *r = "HTTP/1.1 204 No Content\r\n"
                    "Access-Control-Allow-Origin: *\r\n"
                    "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
                    "Access-Control-Allow-Headers: Content-Type\r\n"
                    "Access-Control-Max-Age: 86400\r\n"
                    "Content-Length: 0\r\nConnection: close\r\n\r\n";
    send_all(fd, r, slen(r));
}

void send_err(int fd, const char *err) {
    char body[128], *p = body;
    p = append(p, "{\"result\":\"failure\",\"error\":\"");
    p = append(p, err);
    p = append(p, "\"}");
    *p = 0;
    send_json(fd, 200, body);
}
