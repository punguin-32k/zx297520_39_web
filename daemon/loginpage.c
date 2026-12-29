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

/* Persistent login page / theme configuration for the standalone z39web frontend. */

static void lp_copy(char *dst, int dstsz, const char *src) {
    int i = 0;
    if (dstsz <= 0) return;
    while (src && src[i] && i < dstsz - 1) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}

void lp_strcpy(char *dst, int dstsz, const char *src) {
    lp_copy(dst, dstsz, src);
}

void lp_trim_text(char *s) {
    int n = (int)slen(s);
    int a = 0, i;
    while (a < n && (s[a] == ' ' || s[a] == '\t')) a++;
    if (a > 0) {
        i = 0;
        while (s[a]) s[i++] = s[a++];
        s[i] = 0;
        n = i;
    }
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t')) s[--n] = 0;
}

int lp_text_valid(const char *s, int maxbytes, int allow_empty) {
    int n = (int)slen(s), i;
    if (n == 0) return allow_empty ? 1 : 0;
    if (n > maxbytes) return 0;
    for (i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x20 || c == 0x7f) return 0;
    }
    return 1;
}

int lp_theme_valid(const char *s) {
    int i;
    if (!s || slen(s) != 7 || s[0] != '#') return 0;
    for (i = 1; i < 7; i++) {
        if (hex_val(s[i]) < 0) return 0;
    }
    return 1;
}

void lp_theme_normalize(char *s) {
    int i;
    for (i = 1; i < 7 && s[i]; i++) {
        if (s[i] >= 'a' && s[i] <= 'f') s[i] = (char)(s[i] - 32);
    }
}

void lp_config_defaults(struct lp_config *c) {
    lp_copy(c->user, (int)sizeof(c->user), "管理员");
    lp_copy(c->mate, (int)sizeof(c->mate), "初音");
    lp_copy(c->hint1, (int)sizeof(c->hint1), "在原有web登陆后直接访问39web可以无需登录");
    lp_copy(c->hint2, (int)sizeof(c->hint2), "此处登陆也会登陆原web");
    lp_copy(c->theme, (int)sizeof(c->theme), "#39C5BB");
    c->stripes = 1;
}

void lp_config_load(struct lp_config *c) {
    char buf[1024];
    char *p;
    int n;
    lp_config_defaults(c);
    n = read_file_all(LP_CONF_PATH, buf, (int)sizeof(buf));
    if (n <= 0) return;
    p = buf;
    while (*p) {
        char *line = p;
        char *eol;
        char *eq;
        char *val;
        while (*p && *p != '\n') p++;
        eol = p;
        if (*p == '\n') p++;
        if (eol > line && eol[-1] == '\r') eol--;
        *eol = 0;
        if (!*line) continue;
        eq = line;
        while (*eq && *eq != '=') eq++;
        if (!*eq) continue;
        *eq = 0;
        val = eq + 1;
        if (seq(line, "user") == 0) {
            if (lp_text_valid(val, 48, 0)) lp_copy(c->user, (int)sizeof(c->user), val);
        } else if (seq(line, "mate") == 0) {
            if (lp_text_valid(val, 48, 0)) lp_copy(c->mate, (int)sizeof(c->mate), val);
        } else if (seq(line, "hint1") == 0) {
            if (lp_text_valid(val, 160, 0)) lp_copy(c->hint1, (int)sizeof(c->hint1), val);
        } else if (seq(line, "hint2") == 0) {
            if (lp_text_valid(val, 160, 1)) lp_copy(c->hint2, (int)sizeof(c->hint2), val);
        } else if (seq(line, "theme") == 0) {
            if (lp_theme_valid(val)) {
                lp_copy(c->theme, (int)sizeof(c->theme), val);
                lp_theme_normalize(c->theme);
            }
        } else if (seq(line, "stripes") == 0) {
            c->stripes = (seq(val, "1") == 0) ? 1 : 0;
        }
    }
}

int lp_config_save(const struct lp_config *c) {
    char buf[900];
    char *p = buf;
    int len;
    p = append(p, "user="); p = append(p, c->user); *p++ = '\n';
    p = append(p, "mate="); p = append(p, c->mate); *p++ = '\n';
    p = append(p, "hint1="); p = append(p, c->hint1); *p++ = '\n';
    p = append(p, "hint2="); p = append(p, c->hint2); *p++ = '\n';
    p = append(p, "theme="); p = append(p, c->theme); *p++ = '\n';
    p = append(p, "stripes="); p = append(p, c->stripes ? "1" : "0"); *p++ = '\n';
    *p = 0;
    len = (int)(p - buf);
    if (write_file_all(LP_CONF_TMP, buf, len) != 0) return -1;
    if (sys_rename(LP_CONF_TMP, LP_CONF_PATH) != 0) {
        sys_unlink(LP_CONF_TMP);
        if (write_file_all(LP_CONF_PATH, buf, len) != 0) return -1;
    }
    return 0;
}

static int lp_has_file(const char *path) {
    int fd = sys_open(path, 0);
    if (fd < 0) return 0;
    sys_close(fd);
    return 1;
}

int lp_has_avatar(void) { return lp_has_file(LP_AVATAR_PATH); }
int lp_has_bg(void) { return lp_has_file(LP_BG_PATH); }

static int lp_img_kind(const unsigned char *d, int n) {
    if (n >= 8 && d[0] == 0x89 && d[1] == 'P' && d[2] == 'N' && d[3] == 'G' &&
        d[4] == 0x0D && d[5] == 0x0A && d[6] == 0x1A && d[7] == 0x0A) return 1;
    if (n >= 3 && d[0] == 0xFF && d[1] == 0xD8 && d[2] == 0xFF) return 2;
    return 0;
}

static int lp_wr(int fd, const char *p, int n) {
    int off = 0;
    while (off < n) {
        long w = sys_write(fd, p + off, (unsigned)(n - off));
        if (w <= 0) return -1;
        off += (int)w;
    }
    return 0;
}

/* returns 0 ok, -2 too large, -3 invalid image, -4 read/write failure */
static int lp_store_body(int cfd, const char *first, int firstlen, int total,
                         const char *tmp_path, const char *final_path, int max_size) {
    char chunk[4096];
    unsigned char magic[8];
    int mlen = 0, received = 0, fd, kind;
    long r;
    if (total <= 0) return -3;
    if (total > max_size) return -2;
    if (firstlen < 0) firstlen = 0;
    if (firstlen > total) firstlen = total;
    fd = (int)sc6(SYS_open, (long)tmp_path, 1 | 64 | 512 /*O_WRONLY|O_CREAT|O_TRUNC*/, 0644, 0, 0, 0);
    if (fd < 0) return -4;
    if (firstlen > 0) {
        int mc = firstlen < 8 ? firstlen : 8;
        memcpy(magic, first, (unsigned)mc);
        mlen = mc;
        if (lp_wr(fd, first, firstlen) != 0) { sys_close(fd); sys_unlink(tmp_path); return -4; }
        received = firstlen;
    }
    while (received < total) {
        int want = total - received;
        if (want > (int)sizeof(chunk)) want = (int)sizeof(chunk);
        r = sys_read(cfd, chunk, (unsigned)want);
        if (r <= 0) { sys_close(fd); sys_unlink(tmp_path); return -4; }
        if (mlen < 8) {
            int i = 0;
            while (i < (int)r && mlen < 8) magic[mlen++] = (unsigned char)chunk[i++];
        }
        if (lp_wr(fd, chunk, (int)r) != 0) { sys_close(fd); sys_unlink(tmp_path); return -4; }
        received += (int)r;
    }
    sys_close(fd);
    kind = lp_img_kind(magic, mlen);
    if (!kind) { sys_unlink(tmp_path); return -3; }
    if (sys_rename(tmp_path, final_path) != 0) {
        sys_unlink(tmp_path);
        return -4;
    }
    return 0;
}

static int lp_serve_file(int fd, const char *path, char *buf, int bufsz) {
    int n, kind;
    n = read_file_all(path, buf, bufsz);
    if (n <= 0) return 0;
    kind = lp_img_kind((const unsigned char *)buf, n);
    if (!kind) return 0;
    send_binary(fd, kind == 1 ? "image/png" : "image/jpeg", buf, (unsigned)n);
    return 1;
}

int lp_avatar_store_body(int cfd, const char *first, int firstlen, int total) {
    return lp_store_body(cfd, first, firstlen, total, LP_AVATAR_TMP, LP_AVATAR_PATH, LP_AVATAR_MAX);
}
void lp_avatar_remove(void) { sys_unlink(LP_AVATAR_PATH); }
int lp_avatar_serve(int fd) {
    static char g_lp_avatar[LP_AVATAR_MAX + 1];
    return lp_serve_file(fd, LP_AVATAR_PATH, g_lp_avatar, (int)sizeof(g_lp_avatar));
}

int lp_bg_store_body(int cfd, const char *first, int firstlen, int total) {
    return lp_store_body(cfd, first, firstlen, total, LP_BG_TMP, LP_BG_PATH, LP_BG_MAX);
}
void lp_bg_remove(void) { sys_unlink(LP_BG_PATH); }
int lp_bg_serve(int fd) {
    static char g_lp_bg[LP_BG_MAX + 1];
    return lp_serve_file(fd, LP_BG_PATH, g_lp_bg, (int)sizeof(g_lp_bg));
}
