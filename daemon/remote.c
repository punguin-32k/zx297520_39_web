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

/* Remote-control (terminal_mgmt) configuration helpers.
 * Only available when the szxf optimization profile is active (-o szxf):
 *   terminal_mgmt_enable  enable the remote management daemon at boot
 *   TM_SERVER_NAME        server domain   (e.g. ww.zidianmao.cn)
 *   URI_FIELD             server address / URI path
 *   TM_SERVER_PORT        server port
 * The daemon binary is /bin/terminal_mgmt (started by the stock /etc/rc when
 * terminal_mgmt_enable == 1); its running state is probed via ps. */

int remote_available(void) {
    return seq(optimize_active(), "szxf") == 0;
}

/* At boot the stock /etc/rc starts /bin/terminal_mgmt directly (console output).
 * After z39webd is up, adopt it in a detached child: when remote control is
 * enabled, replace the stock-started process with the pty-supervised one so
 * the output is captured for the web UI. */
void remote_boot_adopt(void) {
    char en[8];
    long pid;
    if (!remote_available()) return;
    en[0] = 0;
    nv_get("terminal_mgmt_enable", en, (int)sizeof(en));
    if (seq(en, "1") != 0) return;
    pid = sc6(SYS_fork, 0, 0, 0, 0, 0, 0);
    if (pid != 0) return;
    if (g_listen_fd >= 0) sys_close(g_listen_fd);
    if (g_lock_fd >= 0) sys_close(g_lock_fd);
    sys_sleep_ms(3000);
    en[0] = 0;
    nv_get("terminal_mgmt_enable", en, (int)sizeof(en));
    if (seq(en, "1") != 0) sys_exit(0);
    {
        char psline[256];
        int tpid = 0, tries;
        for (tries = 0; tries < 15; tries++) {
            if (remote_probe(psline, (int)sizeof(psline), &tpid) && tpid > 0) break;
            sys_sleep_ms(200);
        }
        if (tpid > 0) {
            tm_stop(psline, (int)sizeof(psline), &tpid);
        }
        if (tm_start() == 0) logmsg("[z39webd] remote tm adopted at boot\n");
    }
    sys_exit(0);
}

static int remote_nv_set(const char *key, const char *val) {
    char arg[256], out[64], *p = arg;
    char *argv[4];
    p = append(p, key);
    if (p - arg < (int)sizeof(arg) - 2) *p++ = '=';
    while (*val && p - arg < (int)sizeof(arg) - 1) *p++ = *val++;
    *p = 0;
    argv[0] = "/bin/nv";
    argv[1] = "set";
    argv[2] = arg;
    argv[3] = 0;
    if (run_capture(argv, out, (int)sizeof(out)) < 0) return -1;
    return 0;
}

int remote_set_all(const char *enabled, const char *name, const char *uri, const char *port) {
    int fails = 0;
    if (remote_nv_set("terminal_mgmt_enable", enabled) != 0) fails++;
    if (remote_nv_set("TM_SERVER_NAME", name) != 0) fails++;
    if (remote_nv_set("URI_FIELD", uri) != 0) fails++;
    if (remote_nv_set("TM_SERVER_PORT", port) != 0) fails++;
    return fails == 0 ? 0 : -1;
}

/* returns 1 when a terminal_mgmt process is found, fills the first ps line and its pid */
int remote_probe(char *psline, int psz, int *pid) {
    char *argv[4];
    char out[512];
    int i, n = 0;
    *pid = 0;
    if (psz > 0) psline[0] = 0;
    argv[0] = "/bin/sh";
    argv[1] = "-c";
    argv[2] = "ps 2>/dev/null | grep terminal_mgmt | grep -v grep";
    argv[3] = 0;
    out[0] = 0;
    run_capture(argv, out, (int)sizeof(out));
    for (i = 0; out[i] && out[i] != '\r' && out[i] != '\n'; i++) {
        if (n < psz - 1) psline[n++] = out[i];
    }
    if (psz > 0) psline[n] = 0;
    if (n == 0) return 0;
    {
        int v = 0, any = 0;
        i = 0;
        while (psline[i] == ' ' || psline[i] == '\t') i++;
        while (is_digit(psline[i])) { v = v * 10 + (psline[i] - '0'); i++; any = 1; }
        if (any) *pid = v;
    }
    return 1;
}
