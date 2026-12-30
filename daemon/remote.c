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
 * The backend is selected by the -o/--optimize profile:
 *  - szxf (-o szxf): /bin/terminal_mgmt driven by
 *      terminal_mgmt_enable, TM_SERVER_NAME, URI_FIELD, TM_SERVER_PORT
 *    (started by /etc/rc when enabled; adopted by the pty supervisor).
 *  - remo (-o remo): the REMO DM service. Two firmware generations exist:
 *      old (e.g. zte_ufi): DM runs as a thread inside zte_ufi and reads
 *        remo_dm_main_enable at boot; it starts unless the value is "1"
 *        (default 0 means running). remo_dm_switch is not referenced by the
 *        old binary, so it is written as 1/0 together with the inverted
 *        remo_dm_main_enable (0=enabled / 1=disabled).
 *      new (e.g. MZ32W / zte_mifi, zte_cpe, zte_dm): the host binary
 *        references remo_dm_switch (e.g. remo_mtopt_read/write_dm_switch) and
 *        /etc/rc starts /mnt/userdata/bin/remo_dm_main when
 *        remo_dm_main_enable == "1". Here remo_dm_switch is authoritative
 *        (1=enabled / 0=disabled), the value is mirrored to
 *        /etc_rw/func_nv/remo_dm_switch (and host/path/port files), and
 *        remo_dm_main_enable is set to 1 only when the external binary exists
 *        (always 0 otherwise) so /etc/rc does not reset/reboot when absent.
 *      remo_dm_request_host / remo_dm_request_path / remo_dm_request_port are
 *      shared by both generations; changes take effect after a reboot. */

#define REMO_DM_MSG_KEY 5468

static const char *const REMO_BIN_PATHS[] = {
    "/sbin/zte_ufi", "/bin/zte_ufi",
    "/sbin/zte_mifi", "/bin/zte_mifi",
    "/sbin/zte_cpe", "/bin/zte_cpe",
    "/sbin/zte_dm", "/bin/zte_dm",
    "/mnt/userdata/bin/remo_dm_main", "/mnt/userdata/bin/zte_dm",
    0
};

static const char *const REMO_HOST_PROCS[] = { "zte_ufi", "zte_mifi", "zte_cpe", "zte_dm", 0 };
static const char *const REMO_EXT_PROCS[] = { "remo_dm_main", 0 };

static int remote_file_exists(const char *path) {
    int fd = (int)sc6(SYS_open, (long)path, 0, 0, 0, 0, 0);
    if (fd < 0) return 0;
    sys_close(fd);
    return 1;
}

static int remote_file_contains(const char *path, const char *needle) {
    static char buf[4096 + 64];
    int fd, nlen = (int)slen(needle), keep = 0;
    if (nlen <= 0 || nlen > 63) return 0;
    fd = sys_open(path, 0);
    if (fd < 0) return 0;
    for (;;) {
        long n = sys_read(fd, buf + keep, 4096);
        int total, i;
        if (n <= 0) break;
        total = keep + (int)n;
        for (i = 0; i + nlen <= total; i++) {
            if (memcmp(buf + i, needle, (unsigned)nlen) == 0) {
                sys_close(fd);
                return 1;
            }
        }
        keep = nlen - 1;
        if (keep > total) keep = total;
        if (keep > 0) memcpy(buf, buf + total - keep, (unsigned)keep);
    }
    sys_close(fd);
    return 0;
}

/* New generation REMO firmware: the host service binary references
 * remo_dm_switch or /etc/rc launches the external remo_dm_main service. */
static int remote_style_new(void) {
    static int cache = -1;
    int i;
    if (cache >= 0) return cache;
    for (i = 0; REMO_BIN_PATHS[i]; i++) {
        if (remote_file_exists(REMO_BIN_PATHS[i]) &&
            remote_file_contains(REMO_BIN_PATHS[i], "remo_dm_switch")) {
            cache = 1;
            return cache;
        }
    }
    if (remote_file_contains("/etc/rc", "remo_dm_main")) {
        cache = 1;
        return cache;
    }
    cache = 0;
    return cache;
}

/* Backend selection follows the explicit -o profile; no profile means the
 * remote control feature (endpoints and pages) is disabled. */
int remote_mode(void) {
    const char *p = optimize_active();
    if (seq(p, "remo") == 0) return REMOTE_MODE_REMO;
    if (seq(p, "szxf") == 0) return REMOTE_MODE_SZXF;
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

static void remote_mirror_func_nv(const char *key, const char *val) {
    char path[160], *p = path;
    p = append(p, "/etc_rw/func_nv/");
    p = append(p, key);
    *p = 0;
    write_file_all(path, val, (int)slen(val));
}

static int remote_ext_dm_exists(void) {
    return remote_file_exists("/mnt/userdata/bin/remo_dm_main") ||
           remote_file_exists("/mnt/userdata/bin/zte_dm");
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
    int fails = 0, new_style = remote_style_new();
    const char *on = seq(enabled, "1") == 0 ? "1" : "0";
    if (remote_nv_set("remo_dm_switch", on) != 0) fails++;
    if (new_style) {
        /* /etc/rc starts /mnt/userdata/bin/remo_dm_main only when the binary
         * exists; never leave the flag at 1 without it because the stock rc
         * resets it to 0, saves and reboots in that case. */
        int ext_on = seq(on, "1") == 0 && remote_ext_dm_exists();
        if (remote_nv_set("remo_dm_main_enable", ext_on ? "1" : "0") != 0) fails++;
    } else {
        if (remote_nv_set("remo_dm_main_enable", seq(on, "1") == 0 ? "0" : "1") != 0) fails++;
    }
    if (remote_nv_set("remo_dm_request_host", name) != 0) fails++;
    if (remote_nv_set("remo_dm_request_path", uri) != 0) fails++;
    if (remote_nv_set("remo_dm_request_port", port) != 0) fails++;
    if (new_style) {
        remote_mirror_func_nv("remo_dm_switch", on);
        remote_mirror_func_nv("remo_dm_request_host", name);
        remote_mirror_func_nv("remo_dm_request_path", uri);
        remote_mirror_func_nv("remo_dm_request_port", port);
    }
    if (remote_nv_save() != 0) fails++;
    return fails == 0 ? 0 : -1;
}

int remote_remo_available(void) {
    int i;
    for (i = 0; REMO_BIN_PATHS[i]; i++) {
        if (remote_file_exists(REMO_BIN_PATHS[i])) return 1;
    }
    return 0;
}

int remote_remo_enabled(void) {
    char m[16], s[16];
    m[0] = s[0] = 0;
    nv_get("remo_dm_switch", s, (int)sizeof(s));
    nv_get("remo_dm_main_enable", m, (int)sizeof(m));
    if (remote_style_new()) {
        if (s[0]) return seq(s, "1") == 0;
        if (m[0]) return seq(m, "1") == 0;
        return 0;
    }
    /* old zte_ufi DM thread: starts unless remo_dm_main_enable == "1" */
    if (m[0]) return seq(m, "1") != 0;
    if (s[0]) return seq(s, "1") == 0;
    return 0;
}

/* The old DM thread calls msgget(5468, 0600|IPC_CREAT) before waiting for the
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

static int remote_probe_any(const char *const *names, char *psline, int psz, int *pid) {
    int i, p = 0;
    for (i = 0; names[i]; i++) {
        if (remote_probe_proc(names[i], psline, psz, &p)) {
            if (pid) *pid = p;
            return 1;
        }
    }
    return 0;
}

/* returns 1 when a terminal_mgmt process is found, fills the first ps line and its pid */
int remote_probe(char *psline, int psz, int *pid) {
    return remote_probe_proc("terminal_mgmt", psline, psz, pid);
}

static void remote_fill_proc(const char *line, int p, int *pid, char *psline, int psz) {
    int i;
    if (pid) *pid = p;
    if (psz > 0 && psline) {
        for (i = 0; i < psz - 1 && line[i]; i++) psline[i] = line[i];
        psline[i] = 0;
    }
}

/* REMO running-state probe:
 *  old firmware: the DM thread created its message queue (key 5468) and its
 *    host process (zte_ufi / zte_mifi / zte_cpe / zte_dm) is alive.
 *  new firmware: the external DM app (/mnt/userdata/bin/remo_dm_main) is
 *    alive; otherwise DM is considered active when enabled via remo_dm_switch
 *    and the host service process (which provides or supervises DM on builds
 *    without the external app) is alive. */
int remote_remo_dm_running(int *pid, char *psline, int psz) {
    char line[256];
    int p = 0;
    if (pid) *pid = 0;
    if (psz > 0 && psline) psline[0] = 0;
    if (remote_style_new()) {
        if (remote_probe_any(REMO_EXT_PROCS, line, (int)sizeof(line), &p)) {
            remote_fill_proc(line, p, pid, psline, psz);
            return 1;
        }
        if (!remote_remo_enabled()) return 0;
        if (remote_probe_any(REMO_HOST_PROCS, line, (int)sizeof(line), &p)) {
            remote_fill_proc(line, p, pid, psline, psz);
            return 1;
        }
        return 0;
    }
    if (!remote_remo_dm_queue_active()) return 0;
    if (!remote_probe_any(REMO_HOST_PROCS, line, (int)sizeof(line), &p)) return 0;
    remote_fill_proc(line, p, pid, psline, psz);
    return 1;
}
