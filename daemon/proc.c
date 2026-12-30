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

/* ---------- child process helpers ---------- */
static char *g_envp[] = { "PATH=/bin:/sbin:/usr/bin:/usr/sbin", 0 };

int run_capture_timed(char *const argv[], char *out, int outsz, int timeout_sec,
                             int *truncated, int *timedout, int close_fd);

/* Locate the AT helper. Most ZX297520 firmwares ship /bin/gsmtty; some
 * (e.g. REMO / R1869X squashfs) do not, so the installer drops our own
 * compatible helper into /etc_rw/sbin (path_sh redirect). */
const char *gsmtty_bin(void) {
    static const char *cands[] = {
        "/bin/gsmtty", "/etc_rw/sbin/gsmtty", "/sbin/gsmtty",
        "/etc_ro/sbin/gsmtty", "/usr/bin/gsmtty", "/usr/sbin/gsmtty", 0
    };
    static int found = -1;
    int i;
    if (found >= 0) return cands[found];
    for (i = 0; cands[i]; i++) {
        int fd = sys_open(cands[i], 0);
        if (fd >= 0) { sys_close(fd); found = i; return cands[i]; }
    }
    return cands[0];
}

/* bounded child capture: a hung gsmtty must never block the single-threaded server */
int run_capture(char *const argv[], char *out, int outsz) {
    int truncated = 0, timedout = 0, len;
    if (outsz <= 0) return -1;
    out[0] = 0;
    len = run_capture_timed(argv, out, outsz, CMD_TIMEOUT_SEC, &truncated, &timedout, -1);
    if (timedout) {
        logmsg("[z39webd] timeout: ");
        logmsg(argv[0]);
        if (argv[1]) { logmsg(" "); logmsg(argv[1]); }
        logmsg("\n");
    }
    return len;
}

int run_simple(char *const argv[]) {
    long pid = sc6(SYS_fork, 0, 0, 0, 0, 0, 0);
    int st = 0;
    if (pid == 0) {
        int dn = sys_open("/dev/null", 1);
        if (dn >= 0) { sc6(SYS_dup2, dn, 1, 0, 0, 0, 0); sc6(SYS_dup2, dn, 2, 0, 0, 0, 0); }
        if (g_listen_fd >= 0) sys_close(g_listen_fd);
        if (g_lock_fd >= 0) sys_close(g_lock_fd);
        sc6(SYS_execve, (long)argv[0], (long)argv, (long)g_envp, 0, 0, 0);
        sys_exit(127);
    }
    if (pid < 0) return -1;
    sc6(SYS_wait4, pid, (long)&st, 0, 0, 0, 0);
    return (int)((st >> 8) & 0xff);
}
/* run argv[], capture stdout+stderr; kill the process group on timeout/overflow */
int run_capture_timed(char *const argv[], char *out, int outsz, int timeout_sec,
                             int *truncated, int *timedout, int close_fd) {
    int fds[2];
    long pid;
    int len = 0, st = 0, killed = 0;
    long start;
    *truncated = 0;
    *timedout = 0;
    if (sc6(SYS_pipe, (long)fds, 0, 0, 0, 0, 0) < 0) return -1;
    pid = sc6(SYS_fork, 0, 0, 0, 0, 0, 0);
    if (pid == 0) {
        sc6(SYS_setpgid, 0, 0, 0, 0, 0, 0);
        sys_close(fds[0]);
        sc6(SYS_dup2, fds[1], 1, 0, 0, 0, 0);
        sc6(SYS_dup2, fds[1], 2, 0, 0, 0, 0);
        sys_close(fds[1]);
        {
            int dn = sys_open("/dev/null", 0);
            if (dn >= 0) { sc6(SYS_dup2, dn, 0, 0, 0, 0, 0); if (dn > 0) sys_close(dn); }
        }
        if (g_listen_fd >= 0) sys_close(g_listen_fd);
        if (g_lock_fd >= 0) sys_close(g_lock_fd);
        if (close_fd >= 0 && close_fd != 0 && close_fd != 1 && close_fd != 2) sys_close(close_fd);
        sc6(SYS_execve, (long)argv[0], (long)argv, (long)g_envp, 0, 0, 0);
        sys_exit(127);
    }
    if (pid < 0) { sys_close(fds[0]); sys_close(fds[1]); return -1; }
    sys_close(fds[1]);
    start = sys_time();
    for (;;) {
        struct dbg_pollfd pfd;
        int pr;
        if (len >= outsz - 1) { *truncated = 1; killed = 1; break; }
        pfd.fd = fds[0];
        pfd.events = 1; /* POLLIN */
        pfd.revents = 0;
        pr = (int)sc6(SYS_poll, (long)&pfd, 1, 200, 0, 0, 0);
        if (pr > 0) {
            long n;
            if (!(pfd.revents & 1)) break;
            n = sys_read(fds[0], out + len, (unsigned)(outsz - 1 - len));
            if (n <= 0) break;
            len += (int)n;
        } else if (pr == 0) {
            if (sys_time() - start >= timeout_sec) { *timedout = 1; killed = 1; break; }
        } else {
            break;
        }
    }
    sys_close(fds[0]);
    if (killed) {
        sys_kill((int)(-pid), 9);
        sys_kill((int)pid, 9);
    }
    sc6(SYS_wait4, pid, (long)&st, 0, 0, 0, 0);
    out[len] = 0;
    return len;
}
