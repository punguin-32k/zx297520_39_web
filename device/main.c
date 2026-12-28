#include "z39.h"

int g_listen_fd = -1;

void c_main(long *sp) {
    int sfd;
    struct sockaddr_in sa;
    int one = 1;
    (void)sp;
    logmsg("[z39webd] starting, listening on :39\n");
    sfd = (int)sc6(SYS_socket, AF_INET, SOCK_STREAM, 0, 0, 0, 0);
    if (sfd < 0) { logmsg("[z39webd] socket failed\n"); sys_exit(1); }
    sc6(SYS_setsockopt, sfd, 1 /*SOL_SOCKET*/, SO_REUSEADDR, (long)&one, 4, 0);
    memset(&sa, 0, sizeof(sa));
    sa.family = AF_INET;
    sa.port = htons16(39);
    sa.addr = 0;
    if (sc6(SYS_bind, sfd, (long)&sa, sizeof(sa), 0, 0, 0) < 0) { logmsg("[z39webd] bind failed\n"); sys_exit(2); }
    if (sc6(SYS_listen, sfd, 16, 0, 0, 0, 0) < 0) { logmsg("[z39webd] listen failed\n"); sys_exit(3); }
    g_listen_fd = sfd;
    for (;;) {
        struct sockaddr_in cli;
        int clen = sizeof(cli);
        int cfd;
        char ip[32], *p = ip;
        u8 *b;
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
