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

/* terminal_mgmt supervisor:
 *   /bin/terminal_mgmt is a stock daemon that talks to a remote management
 *   server.  Its log messages are printed to stdout via printf/slog, so when
 *   it is started as `terminal_mgmt &` by /etc/rc its output goes to the
 *   serial console and is lost for the web UI.
 *
 *   This module runs it on a pseudo terminal (line buffered stdout) and copies
 *   everything the daemon writes into TM_LOG_PATH, so the web pages can show
 *   the recent output.  It is used in these ways:
 *     - the 39-port API (POST /remote/set) forks a supervisor when the remote
 *       control daemon is enabled/restarted at runtime;
 *     - remote_boot_adopt() (daemon/remote.c) takes over the stock /etc/rc
 *       started process shortly after boot and restarts it under a supervisor;
 *     - `z39webd --tm-supervise` is kept as an internal/debug entry point.
 */

#define SYS_setsid 66
#define SYS_lseek  19

#define TM_BIN      "/bin/terminal_mgmt"
#define TM_LOG_PATH "/tmp/terminal_mgmt.log"
#define TM_TS_PATH  "/tmp/terminal_mgmt.time"
#define TM_LOG_MAX  65536
#define TM_START_GRACE 3

#define O_CREAT 64
#define O_TRUNC 512
#define O_NOCTTY 256
#define O_APPEND 1024

#define TIOCSPTLCK 0x40045431u
#define TIOCGPTN   0x80045430u
#define TIOCSCTTY  0x540Eu

static char *tm_envp[] = { "PATH=/sbin:/usr/sbin:/bin:/usr/bin", "HOME=/", 0 };

static void tm_write_ts(void) {
    char buf[24], *p = buf;
    p = append_int(p, (int)sys_time());
    *p++ = '\n';
    *p = 0;
    write_file_all(TM_TS_PATH, buf, (int)(p - buf));
}

static void tm_log_str(int fd, const char *s) {
    if (fd >= 0) sys_write(fd, s, slen(s));
}

static int tm_log_open(int trunc) {
    int flags = 1 | O_CREAT | (trunc ? O_TRUNC : O_APPEND);
    return (int)sc6(SYS_open, (long)TM_LOG_PATH, flags, 0644, 0, 0, 0);
}

void tm_supervise_main(void) {
    int master, slave, logfd, ptn = 0, unlock = 0;
    char ptypath[32], *p;
    long child;
    int used = 0, st = 0;
    char buf[1024];

    /* detach from the caller and drop every inherited descriptor */
    sc6(SYS_setsid, 0, 0, 0, 0, 0, 0);
    sys_close(0); sys_close(1); sys_close(2);
    {
        int fd;
        for (fd = 3; fd < 64; fd++) sys_close(fd);
    }
    {
        int dn = (int)sc6(SYS_open, (long)"/dev/null", 2, 0, 0, 0, 0);
        if (dn >= 0) {
            sc6(SYS_dup2, dn, 0, 0, 0, 0, 0);
            sc6(SYS_dup2, dn, 1, 0, 0, 0, 0);
            sc6(SYS_dup2, dn, 2, 0, 0, 0, 0);
            if (dn > 2) sys_close(dn);
        }
    }

    logfd = tm_log_open(1);
    if (logfd < 0) sys_exit(1);

    master = (int)sc6(SYS_open, (long)"/dev/ptmx", 2 | O_NOCTTY, 0, 0, 0, 0);
    if (master < 0) { tm_log_str(logfd, "[z39webd] terminal_mgmt: open /dev/ptmx failed\r\n"); sys_unlink(TM_TS_PATH); sys_exit(1); }
    if (sys_ioctl(master, TIOCSPTLCK, (unsigned)(long)&unlock) != 0 ||
        sys_ioctl(master, TIOCGPTN, (unsigned)(long)&ptn) != 0) {
        tm_log_str(logfd, "[z39webd] terminal_mgmt: pty setup failed\r\n");
        sys_unlink(TM_TS_PATH);
        sys_exit(1);
    }
    p = ptypath;
    p = append(p, "/dev/pts/");
    p = append_int(p, ptn);
    *p = 0;
    slave = (int)sc6(SYS_open, (long)ptypath, 2 | O_NOCTTY, 0, 0, 0, 0);
    if (slave < 0) { tm_log_str(logfd, "[z39webd] terminal_mgmt: open pty slave failed\r\n"); sys_unlink(TM_TS_PATH); sys_exit(1); }

    child = sc6(SYS_fork, 0, 0, 0, 0, 0, 0);
    if (child == 0) {
        char *argv[2];
        sc6(SYS_setsid, 0, 0, 0, 0, 0, 0);
        sys_ioctl(slave, TIOCSCTTY, 0);
        sc6(SYS_dup2, slave, 0, 0, 0, 0, 0);
        sc6(SYS_dup2, slave, 1, 0, 0, 0, 0);
        sc6(SYS_dup2, slave, 2, 0, 0, 0, 0);
        if (slave > 2) sys_close(slave);
        if (master > 2) sys_close(master);
        if (logfd > 2) sys_close(logfd);
        argv[0] = TM_BIN;
        argv[1] = 0;
        sc6(SYS_execve, (long)TM_BIN, (long)argv, (long)tm_envp, 0, 0, 0);
        sys_exit(127);
    }
    if (child < 0) {
        tm_log_str(logfd, "[z39webd] terminal_mgmt: fork failed\r\n");
        sys_unlink(TM_TS_PATH);
        sys_exit(1);
    }
    sys_close(slave);
    tm_write_ts();

    for (;;) {
        long n = sys_read(master, buf, (unsigned)sizeof(buf));
        long i, k = 0;
        if (n <= 0) break;
        /* the pty line discipline turns \n into \r\n; keep plain LF lines */
        for (i = 0; i < n; i++) { if (buf[i] != '\r') buf[k++] = buf[i]; }
        n = k;
        if (n == 0) continue;
        if (used + (int)n > TM_LOG_MAX) {
            /* simple rotation: keep only the latest chunk of output */
            sys_close(logfd);
            logfd = tm_log_open(1);
            used = 0;
            if (logfd < 0) break;
        }
        if (logfd >= 0) {
            long off = 0;
            while (off < n) {
                long w = sys_write(logfd, buf + off, (unsigned)(n - off));
                if (w <= 0) break;
                off += w;
            }
        }
        used += (int)n;
    }
    if (logfd >= 0) sys_close(logfd);
    sys_close(master);
    sc6(SYS_wait4, child, (long)&st, 0, 0, 0, 0);
}

/* fork a detached supervisor; returns 0 on success */
int tm_start(void) {
    long pid;
    tm_write_ts();
    pid = sc6(SYS_fork, 0, 0, 0, 0, 0, 0);
    if (pid == 0) {
        tm_supervise_main();
        sys_exit(0);
    }
    if (pid < 0) { sys_unlink(TM_TS_PATH); return -1; }
    return 0;
}

/* 1 while a start is in its grace period (shows "starting" in the UI) */
int tm_starting(void) {
    char b[24];
    long ts, now;
    if (read_file_all(TM_TS_PATH, b, (int)sizeof(b)) <= 0) return 0;
    ts = parse_dec(b);
    if (ts <= 0) return 0;
    now = sys_time();
    return (now >= ts && now - ts < TM_START_GRACE) ? 1 : 0;
}

/* wait until pid disappears (ms) using kill(pid, 0); returns 1 if gone */
int tm_wait_gone(int pid, int ms) {
    int waited = 0;
    if (pid <= 0) return 1;
    while (waited < ms) {
        if (sc6(SYS_kill, pid, 0, 0, 0, 0, 0) < 0) return 1;
        sys_sleep_ms(100);
        waited += 100;
    }
    return sc6(SYS_kill, pid, 0, 0, 0, 0, 0) < 0 ? 1 : 0;
}

int tm_pid_alive(int pid) {
    if (pid <= 0) return 0;
    return sc6(SYS_kill, pid, 0, 0, 0, 0, 0) == 0 ? 1 : 0;
}

/* terminate a running terminal_mgmt (TERM, then KILL after 1.5 s); returns 1 if one was stopped */
int tm_stop(const char *psline, int psz, int *pid_out) {
    int pid = 0;
    sys_unlink(TM_TS_PATH);
    if (pid_out) *pid_out = 0;
    if (!remote_probe((char *)psline, psz, &pid) || pid <= 0) return 0;
    sys_kill(pid, 15);
    if (!tm_wait_gone(pid, 1500)) {
        sys_kill(pid, 9);
        tm_wait_gone(pid, 800);
    }
    /* give the supervisor a moment to drain the pty and exit */
    sys_sleep_ms(100);
    if (pid_out) *pid_out = pid;
    return 1;
}

/* read the last maxn-1 bytes of the captured log into out; returns length */
int tm_log_tail(char *out, int maxn) {
    int fd, len = 0;
    long sz;
    if (maxn <= 1) return -1;
    out[0] = 0;
    fd = (int)sc6(SYS_open, (long)TM_LOG_PATH, 0, 0, 0, 0, 0);
    if (fd < 0) return -1;
    sz = sc6(SYS_lseek, fd, 0, 2 /*SEEK_END*/, 0, 0, 0);
    if (sz < 0) { sys_close(fd); return -1; }
    if (sz > (long)(maxn - 1)) {
        sc6(SYS_lseek, fd, sz - (long)(maxn - 1), 0, 0, 0, 0);
    } else {
        sc6(SYS_lseek, fd, 0, 0, 0, 0, 0);
    }
    for (;;) {
        long n = sys_read(fd, out + len, (unsigned)(maxn - 1 - len));
        if (n <= 0) break;
        len += (int)n;
        if (len >= maxn - 1) break;
    }
    sys_close(fd);
    out[len] = 0;
    return len;
}
