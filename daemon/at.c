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
 * libatutils.so uses to talk to farps):
 *   - per-request reply queue created with key 4402..4659
 *   - request sent to the shared queue key 4111, header 16 bytes + 3488B data:
 *     f4=4111, f8=reply key, f12=request type, f14=3496, magic=0x3a3a3a3a
 *   - farps replies on the per-request queue with the matching response type,
 *     AT transcript starting at offset 20 (after the 4-byte SysV mtype and
 *     16-byte header)
 * Two protocol generations exist:
 *   - legacy (e.g. MZ805 / UZ901): request 0x152d, reply 0x152f
 *   - DEMO SDK / 2023 firmware (e.g. WZ2_CN_XX_TH_P42U05_W_09_20230605):
 *     request 0x152e, reply 0x1530
 * The first request probes the legacy type briefly; on timeout it retries the
 * DEMO type and caches whichever protocol answered.  No external gsmtty
 * binary or libatutils.so dependency is needed. */

#define AT_REQ_LEGACY 0x152d
#define AT_RSP_LEGACY 0x152f
#define AT_REQ_DEMO 0x152e
#define AT_RSP_DEMO 0x1530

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
/* 0 = not probed yet, 1 = legacy 0x152d/0x152f, 2 = DEMO 0x152e/0x1530 */
static int g_at_proto;

static int at_request_one(const char *cmd, char *out, int outsz, int timeout_sec,
                          int req_type, int rsp_type, int *truncated, int *timedout) {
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
    s_req.f12 = (unsigned short)req_type;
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
            if (s_rsp.f12 == (unsigned short)rsp_type) break;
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

int at_request_timed(const char *cmd, char *out, int outsz, int timeout_sec,
                     int *truncated, int *timedout) {
    int rc, probe_sec;
    if (!cmd || !*cmd || outsz <= 0) return -1;
    if (timeout_sec < 1) timeout_sec = 1;
    if (g_at_proto == 0) {
        /* legacy farps first (fast reply on MZ805/UZ901); on timeout try the DEMO protocol */
        probe_sec = timeout_sec > 1 ? 1 : timeout_sec;
        rc = at_request_one(cmd, out, outsz, probe_sec, AT_REQ_LEGACY, AT_RSP_LEGACY, truncated, timedout);
        if (rc == 0) { g_at_proto = 1; return 0; }
        if (rc != -2) return rc;
        rc = at_request_one(cmd, out, outsz, timeout_sec, AT_REQ_DEMO, AT_RSP_DEMO, truncated, timedout);
        if (rc == 0) { g_at_proto = 2; return 0; }
        return rc;
    }
    if (g_at_proto == 2) {
        return at_request_one(cmd, out, outsz, timeout_sec, AT_REQ_DEMO, AT_RSP_DEMO, truncated, timedout);
    }
    return at_request_one(cmd, out, outsz, timeout_sec, AT_REQ_LEGACY, AT_RSP_LEGACY, truncated, timedout);
}

int at_request(const char *cmd, char *out, int outsz, int timeout_sec) {
    return at_request_timed(cmd, out, outsz, timeout_sec, 0, 0);
}
