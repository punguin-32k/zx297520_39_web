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

int g_listen_fd = -1;
int g_lock_fd = -1;

static void show_notice(void) {
    logmsg("zx297520_39_webd - device-side helper daemon for ZX297520 / MZ805 MiFi devices\n");
    logmsg("Copyright (C) punguin-32k 2010~2028\n");
    logmsg("\n");
    logmsg("This program is free software: you can redistribute it and/or modify\n");
    logmsg("it under the terms of the GNU Affero General Public License as published\n");
    logmsg("by the Free Software Foundation, either version 3 of the License, or\n");
    logmsg("(at your option) any later version.\n");
    logmsg("\n");
    logmsg("This program is distributed in the hope that it will be useful,\n");
    logmsg("but WITHOUT ANY WARRANTY; without even the implied warranty of\n");
    logmsg("MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the\n");
    logmsg("GNU Affero General Public License for more details.\n");
    logmsg("\n");
    logmsg("You should have received a copy of the GNU Affero General Public License\n");
    logmsg("along with this program.  If not, see <https://www.gnu.org/licenses/>.\n");
    logmsg("\n");
    logmsg("Contact us at punguin2023@163.com\n");
}

static void show_version(void) {
    logmsg("zx297520_39_webd " Z39_VERSION "\n");
    logmsg(Z39_BANNER "\n");
    logmsg("Project: " Z39_PROJECT_URL "\n");
    logmsg("\n");
    show_notice();
}

static void show_help(void) {
    show_version();
    logmsg("\n");
    logmsg("Usage: z39webd [OPTIONS]\n");
    logmsg("\n");
    logmsg("A freestanding ARM Linux helper daemon for ZX297520 / MZ805 devices.\n");
    logmsg("Listens on the configured port and exposes JSON HTTP APIs plus an optional\n");
    logmsg("standalone web file server.\n");
    logmsg("\n");
    logmsg("Options:\n");
    logmsg("  -h, --help              Show this help message and exit\n");
    logmsg("  -V, --version           Show version and project information and exit\n");
    logmsg("  -p, --port <port>       TCP listen port (default: 39)\n");
    logmsg("  -s, --s <dir>           Run web files separately: serve static web files from\n");
    logmsg("                          <dir> on the listening port (default: /etc_ro/z39_web;\n");
    logmsg("                          alias: --serve)\n");
    logmsg("      --fetch <url> <file> Download <url> to <file> (helper for ota.sh)\n");
    logmsg("  -i, --ignore-lock       Ignore the single-instance lock\n");
    logmsg("  -f, --lock-file <path>  Lock file path (default: /tmp/z39webd.lock)\n");
    logmsg("  -o, --optimize <profile> Apply the runtime profile and web NV overrides\n");
    logmsg("                          (profiles: szxf: band_select_enable=0,\n");
    logmsg("                          cstm_webui_bandselect=0, cstm_webui_imei=0,\n");
    logmsg("                          cstm_webui_ttl=0; remo: REMO DM remote with\n");
    logmsg("                          automatic generation detection; remo-a /\n");
    logmsg("                          remo-b / remo-c: force early / middle / late\n");
    logmsg("                          REMO DM generation; qrzl: QRZL cloud control\n");
    logmsg("                          (qrzl_app / qrzl_vsim); alk: ALK cloud\n");
    logmsg("                          control (iccid_check))\n");
}

static void cli_error(const char *msg, const char *arg) {
    char buf[320], *p = buf;
    p = append(p, "z39webd: ");
    p = append(p, msg);
    if (arg && *arg) { p = append(p, ": "); p = append(p, arg); }
    p = append(p, "\nTry 'z39webd --help' for more information.\n");
    *p = 0;
    logmsg(buf);
    sys_exit(2);
}

static int parse_port(const char *s) {
    int v = 0, any = 0;
    while (*s) {
        if (!is_digit(*s)) return -1;
        v = v * 10 + (*s - '0');
        if (v > 65535) return -1;
        s++; any = 1;
    }
    return (any && v >= 1) ? v : -1;
}

static int opt_name_eq(const char *name, const char *eq, const char *lit) {
    int n = eq ? (int)(eq - name) : (int)slen(name);
    return n == (int)slen(lit) && memcmp(name, lit, (unsigned)n) == 0;
}

static const char *need_value(int argc, char **argv, int *i, const char *optname, const char *eqval) {
    if (eqval) {
        if (!*eqval) cli_error("option requires an argument", optname);
        return eqval;
    }
    if (*i + 1 >= argc) cli_error("option requires an argument", optname);
    (*i)++;
    return argv[*i];
}

/* returns fd on success, -1 if the lock file cannot be opened, -2 if already locked */
static int acquire_lock(const char *path) {
    int fd;
    char b[16], *p = b;
    int pid;
    fd = (int)sc6(SYS_open, (long)path, 2 | 64 /*O_RDWR|O_CREAT*/, 0666, 0, 0, 0);
    if (fd < 0) return -1;
    if (sys_flock(fd, LOCK_EX | LOCK_NB) != 0) {
        sys_close(fd);
        return -2;
    }
    pid = (int)sc6(SYS_getpid, 0, 0, 0, 0, 0, 0);
    p = append_int(p, pid);
    *p++ = '\n';
    sys_write(fd, b, (unsigned)(p - b));
    return fd;
}

void c_main(long *sp) {
    int sfd;
    struct sockaddr_in sa;
    int one = 1;
    int argc = (int)sp[0];
    char **argv = (char **)(sp + 1);
    int i;
    int port = 39;
    const char *lock_file = "/tmp/z39webd.lock";
    const char *optimize = 0;
    int ignore_lock = 0;

    /* internal helper mode: pty supervisor for /bin/terminal_mgmt */
    if (argc >= 2 && seq(argv[1], "--tm-supervise") == 0) {
        tm_supervise_main();
        sys_exit(0);
    }
    /* internal helper mode: fetch <url> <outfile> (used by ota.sh on firmware without wget) */
    if (argc >= 4 && seq(argv[1], "--fetch") == 0) {
        sys_exit(update_cli_fetch(argv[2], argv[3]));
    }

    for (i = 1; i < argc; i++) {
        char *a = argv[i];
        if (seq(a, "--") == 0) {
            if (i + 1 < argc) cli_error("unexpected argument", argv[i + 1]);
            break;
        }
        if (a[0] == '-' && a[1] == '-') {
            char *name = a + 2;
            char *eq = 0, *q;
            for (q = name; *q; q++) if (*q == '=') { eq = q; break; }
            if (opt_name_eq(name, eq, "help")) {
                if (eq) cli_error("option does not allow an argument", a);
                show_help(); sys_exit(0);
            }
            if (opt_name_eq(name, eq, "version")) {
                if (eq) cli_error("option does not allow an argument", a);
                show_version(); sys_exit(0);
            }
            if (opt_name_eq(name, eq, "port")) {
                const char *v = need_value(argc, argv, &i, "--port", eq ? eq + 1 : 0);
                port = parse_port(v);
                if (port <= 0) cli_error("invalid port", v);
                continue;
            }
            if (opt_name_eq(name, eq, "s") || opt_name_eq(name, eq, "serve")) {
                const char *v = need_value(argc, argv, &i, eq ? a : "--s", eq ? eq + 1 : 0);
                if (slen(v) >= 192) cli_error("web root path too long", v);
                web_set_root(v);
                continue;
            }
            if (opt_name_eq(name, eq, "ignore-lock") || opt_name_eq(name, eq, "no-lock")) {
                if (eq) cli_error("option does not allow an argument", a);
                ignore_lock = 1;
                continue;
            }
            if (opt_name_eq(name, eq, "lock-file")) {
                const char *v = need_value(argc, argv, &i, "--lock-file", eq ? eq + 1 : 0);
                if (slen(v) >= 192) cli_error("lock file path too long", v);
                lock_file = v;
                continue;
            }
            if (opt_name_eq(name, eq, "optimize")) {
                const char *v = need_value(argc, argv, &i, "--optimize", eq ? eq + 1 : 0);
                if (!optimize_valid(v)) cli_error("invalid optimize profile", v);
                optimize = v;
                continue;
            }
            cli_error("unrecognized option", a);
        } else if (a[0] == '-' && a[1]) {
            char c = a[1];
            const char *rest = a + 2;
            const char *v;
            if (c == 'h' && !*rest) { show_help(); sys_exit(0); }
            if ((c == 'V' || c == 'v') && !*rest) { show_version(); sys_exit(0); }
            if (c == 'i' && !*rest) { ignore_lock = 1; continue; }
            if (c == 'p' || c == 's' || c == 'f' || c == 'o') {
                if (*rest) v = rest;
                else {
                    if (i + 1 >= argc) cli_error("option requires an argument", a);
                    v = argv[++i];
                }
                if (c == 'p') {
                    port = parse_port(v);
                    if (port <= 0) cli_error("invalid port", v);
                } else if (c == 's') {
                    if (slen(v) >= 192) cli_error("web root path too long", v);
                    web_set_root(v);
                } else if (c == 'o') {
                    if (!optimize_valid(v)) cli_error("invalid optimize profile", v);
                    optimize = v;
                } else {
                    if (slen(v) >= 192) cli_error("lock file path too long", v);
                    lock_file = v;
                }
                continue;
            }
            cli_error("invalid option", a);
        } else {
            cli_error("unexpected argument", a);
        }
    }

    if (!ignore_lock) {
        g_lock_fd = acquire_lock(lock_file);
        if (g_lock_fd == -2) {
            logmsg("[z39webd] another instance is already running (lock: ");
            logmsg(lock_file);
            logmsg("); use --ignore-lock to override\n");
            sys_exit(4);
        }
        if (g_lock_fd < 0) {
            logmsg("[z39webd] cannot open lock file: ");
            logmsg(lock_file);
            logmsg("; use --ignore-lock to override\n");
            sys_exit(5);
        }
    } else {
        logmsg("[z39webd] single-instance lock ignored\n");
    }

    logmsg("[z39webd] ");
    logmsg(Z39_BANNER);
    logmsg(" ");
    logmsg(Z39_VERSION);
    logmsg(", listening on :");
    {
        char nb[12], *np = nb;
        np = append_int(np, port);
        *np = 0;
        logmsg(nb);
    }
    logmsg(", web root: ");
    logmsg(web_get_root());
    logmsg("\n");
    show_notice();

    if (optimize) optimize_apply(optimize);
    ttl_boot_apply();

    sfd = (int)sc6(SYS_socket, AF_INET, SOCK_STREAM, 0, 0, 0, 0);
    if (sfd < 0) { logmsg("[z39webd] socket failed\n"); sys_exit(1); }
    sc6(SYS_setsockopt, sfd, 1 /*SOL_SOCKET*/, SO_REUSEADDR, (long)&one, 4, 0);
    memset(&sa, 0, sizeof(sa));
    sa.family = AF_INET;
    sa.port = htons16((u16)port);
    sa.addr = 0;
    if (sc6(SYS_bind, sfd, (long)&sa, sizeof(sa), 0, 0, 0) < 0) { logmsg("[z39webd] bind failed\n"); sys_exit(2); }
    if (sc6(SYS_listen, sfd, 16, 0, 0, 0, 0) < 0) { logmsg("[z39webd] listen failed\n"); sys_exit(3); }
    g_listen_fd = sfd;
    remote_boot_adopt();
    for (;;) {
        struct sockaddr_in cli;
        int clen = sizeof(cli);
        int cfd;
        struct dbg_pollfd pfd;
        int pr;
        char ip[32], *p = ip;
        u8 *b;
        pfd.fd = sfd;
        pfd.events = 1; /* POLLIN */
        pfd.revents = 0;
        pr = (int)sc6(SYS_poll, (long)&pfd, 1, 1000, 0, 0, 0);
        update_tick();
        if (pr <= 0) continue;
        cfd = (int)sc6(SYS_accept, sfd, (long)&cli, (long)&clen, 0, 0, 0);
        if (cfd < 0) continue;
        b = (u8 *)&cli.addr;
        /* format IP properly */
        {
            int v = b[0], d;
            char tmp[4];
            p = ip;
            d = 0;
            while (v && d < 3) { tmp[d++] = (char)('0' + v % 10); v /= 10; }
            if (!d) tmp[d++] = '0';
            while (d) *p++ = tmp[--d];
            *p++ = '.';
            v = b[1]; d = 0;
            while (v && d < 3) { tmp[d++] = (char)('0' + v % 10); v /= 10; }
            if (!d) tmp[d++] = '0';
            while (d) *p++ = tmp[--d];
            *p++ = '.';
            v = b[2]; d = 0;
            while (v && d < 3) { tmp[d++] = (char)('0' + v % 10); v /= 10; }
            if (!d) tmp[d++] = '0';
            while (d) *p++ = tmp[--d];
            *p++ = '.';
            v = b[3]; d = 0;
            while (v && d < 3) { tmp[d++] = (char)('0' + v % 10); v /= 10; }
            if (!d) tmp[d++] = '0';
            while (d) *p++ = tmp[--d];
            *p = 0;
        }
        handle_client(cfd, ip);
        for (;;) {
            int st = 0;
            long r = sc6(SYS_wait4, -1, (long)&st, 1 /*WNOHANG*/, 0, 0, 0);
            if (r <= 0) break;
        }
    }
}

__attribute__((naked)) void _start(void) {
    __asm__ volatile(
        "mov r0, sp\n"
        "bl  c_main\n"
        "mov r7, #1\n"
        "mov r0, #0\n"
        "svc #0\n"
    );
}
