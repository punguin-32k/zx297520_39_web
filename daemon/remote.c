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

/* Remote-control configuration helpers.
 *
 * Two backends are supported:
 *  - szxf optimization profile (-o szxf): /bin/terminal_mgmt driven by
 *      terminal_mgmt_enable, TM_SERVER_NAME, URI_FIELD, TM_SERVER_PORT
 *    (started by /etc/rc when enabled; adopted by the pty supervisor).
 *  - REMO DM service (built into zte_ufi):
 *      remo_dm_switch        documented DM switch (1=on, 0=off)
 *      remo_dm_main_enable   checked by the zte_ufi DM thread at boot:
 *                            anything other than "1" starts the DM main loop,
 *                            so it is written as 0=enabled / 1=disabled
 *      remo_dm_request_host  DM server domain
 *      remo_dm_request_path  DM server path
 *      remo_dm_request_port  DM server port
 *    The DM thread runs inside zte_ufi (SysV message queue key 5468) and
 *    (re)reads its configuration at boot, so changes take effect on reboot. */

#define REMO_DM_MSG_KEY 5468

static int remote_file_exists(const char *path) {
    int fd = (int)sc6(SYS_open, (long)path, 0, 0, 0, 0, 0);
    if (fd < 0) return 0;
    sys_close(fd);
    return 1;
}

static int remote_has_remo_nv(void) {
    static const char *const keys[] = { "remo_dm_main_enable", "remo_dm_switch", 0 };
    char v[64];
    int i;
    for (i = 0; keys[i]; i++) {
        v[0] = 0;
        if (nv_get(keys[i], v, (int)sizeof(v)) == 0 && v[0]) return 1;
    }
    return 0;
}

int remote_mode(void) {
    if (seq(optimize_active(), "szxf") == 0) return REMOTE_MODE_SZXF;
    if (is_remo() || remote_has_remo_nv()) return REMOTE_MODE_REMO;
    return REMOTE_MODE_NONE;
}

const char *remote_mode_name(void) {
    int m = remote_mode();
    if (m == REMOTE_MODE_SZXF) return "szxf";
    if (m == REMOTE_MODE_REMO) return "remo";
    return "";
}

int remote_available(void) {
    return remote_mode() != REMOTE_MODE_NONE;
}

/* At boot the stock /etc/rc starts /bin/terminal_mgmt directly (console output).
 * After z39webd is up, adopt it in a detached child: when remote control is
 * enabled, replace the stock-started process with the pty-supervised one so
 * the output is captured for the web UI. */
void remote_boot_adopt(void) {
    char en[8];
    long pid;
    if (remote_mode() != REMOTE_MODE_SZXF) return;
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

static int remote_nv_save(void) {
    char *argv[3];
    char out[64];
    argv[0] = "/bin/nv";
    argv[1] = "save";
    argv[2] = 0;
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

int remote_remo_set(const char *enabled, const char *name, const char *uri, const char *port) {
    int fails = 0;
    const char *on = seq(enabled, "1") == 0 ? "1" : "0";
    const char *main_val = seq(enabled, "1") == 0 ? "0" : "1";
    if (remote_nv_set("remo_dm_switch", on) != 0) fails++;
    if (remote_nv_set("remo_dm_main_enable", main_val) != 0) fails++;
    if (remote_nv_set("remo_dm_request_host", name) != 0) fails++;
    if (remote_nv_set("remo_dm_request_path", uri) != 0) fails++;
    if (remote_nv_set("remo_dm_request_port", port) != 0) fails++;
    if (remote_nv_save() != 0) fails++;
    return fails == 0 ? 0 : -1;
}

int remote_remo_available(void) {
    return remote_file_exists("/sbin/zte_ufi") || remote_file_exists("/bin/zte_ufi") ||
           remote_file_exists("/sbin/zte_mifi") || remote_file_exists("/bin/zte_mifi");
}

/* zte_ufi DM thread: starts unless remo_dm_main_enable == "1".
 * If only remo_dm_switch exists (other builds), fall back to 1=enabled. */
int remote_remo_enabled(void) {
    char m[16], s[16];
    m[0] = s[0] = 0;
    nv_get("remo_dm_main_enable", m, (int)sizeof(m));
    nv_get("remo_dm_switch", s, (int)sizeof(s));
    if (m[0]) return seq(m, "1") != 0;
    if (s[0]) return seq(s, "1") == 0;
    return 0;
}

/* The DM thread calls msgget(5468, 0600|IPC_CREAT) before waiting for the
 * network; its queue is listed in /proc/sysvipc/msg while the thread ran. */
static int remote_remo_dm_queue_active(void) {
    static char buf[8192];
    char *p = buf;
    int n = read_file_all("/proc/sysvipc/msg", buf, (int)sizeof(buf));
    if (n <= 0) return 0;
    while (*p) {
        char *eol = p;
        long key = 0;
        int any = 0;
        while (*eol && *eol != '\n') eol++;
        while (*p == ' ' || *p == '\t') p++;
        while (is_digit(*p)) { key = key * 10 + (*p - '0'); p++; any = 1; }
        if (any && key == REMO_DM_MSG_KEY && (*p == ' ' || *p == '\t')) return 1;
        p = *eol ? eol + 1 : eol;
    }
    return 0;
}

static int remote_probe_proc(const char *name, char *psline, int psz, int *pid) {
    char *argv[4];
    char cmd[128];
    char out[512];
    char *cp = cmd;
    int i, n = 0;
    *pid = 0;
    if (psz > 0) psline[0] = 0;
    cp = append(cp, "ps 2>/dev/null | grep ");
    cp = append(cp, name);
    cp = append(cp, " | grep -v grep");
    *cp = 0;
    argv[0] = "/bin/sh";
    argv[1] = "-c";
    argv[2] = cmd;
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

/* returns 1 when a terminal_mgmt process is found, fills the first ps line and its pid */
int remote_probe(char *psline, int psz, int *pid) {
    return remote_probe_proc("terminal_mgmt", psline, psz, pid);
}

/* REMO: running when the DM thread created its message queue and the host
 * process (zte_ufi/zte_mifi) is alive; fills pid/psline with that process. */
int remote_remo_dm_running(int *pid, char *psline, int psz) {
    char line[256];
    int p = 0, i;
    if (pid) *pid = 0;
    if (psz > 0 && psline) psline[0] = 0;
    if (!remote_remo_dm_queue_active()) return 0;
    if (!remote_probe_proc("zte_ufi", line, (int)sizeof(line), &p) &&
        !remote_probe_proc("zte_mifi", line, (int)sizeof(line), &p)) return 0;
    if (pid) *pid = p;
    if (psz > 0 && psline) {
        for (i = 0; i < psz - 1 && line[i]; i++) psline[i] = line[i];
        psline[i] = 0;
    }
    return 1;
}
