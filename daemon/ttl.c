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

/* TTL setting (szxf/F231 style).
 * The value is persisted in /etc_rw/z39web_ttl (userdata, survives reboot) and
 * mirrored into runtime NV ttl_value. On boot ttl_boot_apply() re-applies the
 * saved value; ttl_apply() applies it immediately:
 *   - /proc/sys/net/ipv4/ip_default_ttl = ttl
 *   - iptables mangle PREROUTING TTL rules:
 *       br0 -> ttl, wan1 / eth0 / wlan0-vxd -> ttl + 1 */

#define TTL_FILE "/etc_rw/z39web_ttl"
#define TTL_TMP  "/etc_rw/z39web_ttl.tmp"

static int ttl_parse(const char *buf, int *ttl) {
    char b[16];
    int i = 0;
    long v;
    while (buf[i] && i < (int)sizeof(b) - 1 && buf[i] != '\r' && buf[i] != '\n' && buf[i] != ' ') { b[i] = buf[i]; i++; }
    b[i] = 0;
    if (!digits_only(b, 1, 3)) return -1;
    v = parse_dec(b);
    if (v < 1 || v > 255) return -1;
    *ttl = (int)v;
    return 0;
}

int ttl_read(int *ttl) {
    char buf[32];
    buf[0] = 0;
    if (read_file_all(TTL_FILE, buf, (int)sizeof(buf)) > 0 && ttl_parse(buf, ttl) == 0) return 0;
    if (nv_get("ttl_value", buf, (int)sizeof(buf)) == 0 && ttl_parse(buf, ttl) == 0) return 0;
    /* unset everywhere: fall back to the kernel default TTL */
    if (read_file_all("/proc/sys/net/ipv4/ip_default_ttl", buf, (int)sizeof(buf)) > 0 && ttl_parse(buf, ttl) == 0) return 0;
    return -1;
}

static void ttl_run(const char *cmd) {
    char *argv[4];
    char out[192];
    argv[0] = "/bin/sh";
    argv[1] = "-c";
    argv[2] = (char *)cmd;
    argv[3] = 0;
    run_capture(argv, out, (int)sizeof(out));
}

static char *ttl_cmd_del(char *p, const char *ifname, int ttl) {
    p = append(p, "/bin/iptables -t mangle -D PREROUTING -i ");
    p = append(p, ifname);
    p = append(p, " -j TTL --ttl-set ");
    p = append_int(p, ttl);
    p = append(p, " 2>/dev/null; ");
    return p;
}

static char *ttl_cmd_add(char *p, const char *ifname, int ttl) {
    p = append(p, "/bin/iptables -t mangle -A PREROUTING -i ");
    p = append(p, ifname);
    p = append(p, " -j TTL --ttl-set ");
    p = append_int(p, ttl);
    p = append(p, "; ");
    return p;
}

int ttl_apply(int ttl) {
    char nvarg[32], cmd[1024], *p;
    int old = 0, have_old;
    if (ttl < 1 || ttl > 255) return -1;
    have_old = (ttl_read(&old) == 0);
    {
        char *argv[4];
        char out[64];
        p = nvarg;
        p = append(p, "ttl_value=");
        p = append_int(p, ttl);
        *p = 0;
        argv[0] = "/bin/nv";
        argv[1] = "set";
        argv[2] = nvarg;
        argv[3] = 0;
        if (run_capture(argv, out, (int)sizeof(out)) < 0) return -1;
    }
    p = cmd;
    if (have_old) {
        p = ttl_cmd_del(p, "br0", old);
        p = ttl_cmd_del(p, "wan1", old + 1);
        p = ttl_cmd_del(p, "eth0", old + 1);
        p = ttl_cmd_del(p, "wlan0-vxd", old + 1);
    }
    p = ttl_cmd_add(p, "br0", ttl);
    p = ttl_cmd_add(p, "wan1", ttl + 1);
    p = ttl_cmd_add(p, "eth0", ttl + 1);
    p = ttl_cmd_add(p, "wlan0-vxd", ttl + 1);
    p = append(p, "echo ");
    p = append_int(p, ttl);
    p = append(p, " > /proc/sys/net/ipv4/ip_default_ttl");
    *p = 0;
    ttl_run(cmd);
    /* persist for the next boot (userdata is writable; NV ttl_value is runtime only) */
    {
        char vbuf[16], *q = vbuf;
        q = append_int(q, ttl);
        *q++ = '\n';
        *q = 0;
        if (write_file_all(TTL_TMP, vbuf, (int)(q - vbuf)) == 0) {
            if (sys_rename(TTL_TMP, TTL_FILE) != 0) {
                sys_unlink(TTL_TMP);
                write_file_all(TTL_FILE, vbuf, (int)(q - vbuf));
            }
        }
    }
    return 0;
}

int ttl_boot_apply(void) {
    char buf[32];
    int ttl;
    if (read_file_all(TTL_FILE, buf, (int)sizeof(buf)) <= 0) return 0;
    if (ttl_parse(buf, &ttl) != 0) return -1;
    return ttl_apply(ttl);
}
