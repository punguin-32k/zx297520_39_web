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

/* AT bridge implemented directly on SysV message queues (the same protocol
 * libatutils.so get_modem_info() uses to talk to farps):
 *   - per-request reply queue created with key 4402..4659
 *   - request sent to the shared queue key 4111, header 16 bytes + 3488B data
 *   - farps replies on the per-request queue with type 0x152f, AT transcript
 *     starting at offset 20 (after the 4-byte SysV mtype and 16-byte header)
 * No external gsmtty binary or libatutils.so dependency is needed. */

struct at_ipc_msg {
    long mtype;
    int f4;
    int f8;
    unsigned short f12;
    unsigned short f14;
    int magic;
    char data[3496];
};

static struct at_ipc_msg s_req;
static struct at_ipc_msg s_rsp;

int at_request_timed(const char *cmd, char *out, int outsz, int timeout_sec,
                     int *truncated, int *timedout) {
    int key, len, i, ticks;
    long qid = -1, gq;
    long rv;
    u32 *w;
    const char *p;
    char *q;
    if (outsz <= 0) return -1;
    out[0] = 0;
    if (truncated) *truncated = 0;
    if (timedout) *timedout = 0;
    if (!cmd || !*cmd) return -1;
    if (timeout_sec < 1) timeout_sec = 1;

    for (key = AT_IPC_KEY_BASE; key <= AT_IPC_KEY_MAX; key++) {
        qid = sc6(SYS_msgget, key, 0x780, 0, 0, 0, 0);
        if (qid >= 0) break;
    }
    if (qid < 0) return -1;
    gq = sc6(SYS_msgget, AT_IPC_QKEY, 0, 0, 0, 0, 0);
    if (gq < 0) {
        sc6(SYS_msgctl, qid, 0, 0, 0, 0, 0);
        return -1;
    }

    memset(&s_req, 0, sizeof(s_req));
    s_req.mtype = 1;
    s_req.f4 = AT_IPC_QKEY;
    s_req.f8 = key;
    s_req.f12 = 0x152d;
    s_req.f14 = 3496;
    s_req.magic = 0x3a3a3a3a;
    len = slen(cmd);
    if (len > 3486) len = 3486;
    memcpy(s_req.data, cmd, (unsigned)len);
    if (len < 2 || cmd[len - 2] != '\r' || cmd[len - 1] != '\n') {
        s_req.data[len++] = '\r';
        s_req.data[len++] = '\n';
    }
    w = (u32 *)(s_req.data + 3488);
    w[0] = (u32)len;
    w[1] = 0;

    for (;;) {
        rv = sc6(SYS_msgsnd, gq, (long)&s_req, 3512, 0, 0, 0);
        if (rv == -4) continue; /* EINTR */
        break;
    }
    if (rv < 0) {
        sc6(SYS_msgctl, qid, 0, 0, 0, 0, 0);
        return -1;
    }

    ticks = 0;
    for (;;) {
        memset(&s_rsp, 0, sizeof(s_rsp));
        rv = sc6(SYS_msgrcv, qid, (long)&s_rsp, 3516, 0, 0x800, 0);
        if (rv >= 0) {
            if (s_rsp.f12 == 0x152f) break;
            continue; /* not an AT reply, keep waiting */
        }
        if (rv == -4) continue; /* EINTR */
        if (ticks >= timeout_sec * 100) {
            sc6(SYS_msgctl, qid, 0, 0, 0, 0, 0);
            if (timedout) *timedout = 1;
            return -2;
        }
        sys_sleep_ms(10);
        ticks++;
    }
    sc6(SYS_msgctl, qid, 0, 0, 0, 0, 0);

    /* rv = bytes copied into mtext (header 16 + text) */
    len = (int)rv - 16;
    if (len < 0) len = 0;
    if (len > 3496) len = 3496;
    p = s_rsp.data;
    q = out;
    i = 0;
    while (i < len && *p) {
        if (i >= outsz - 1) {
            if (truncated) *truncated = 1;
            break;
        }
        *q++ = *p++;
        i++;
    }
    *q = 0;
    return 0;
}

int at_request(const char *cmd, char *out, int outsz, int timeout_sec) {
    return at_request_timed(cmd, out, outsz, timeout_sec, 0, 0);
}
