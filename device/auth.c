#include "z39.h"

int nv_get(const char *key, char *out, int outsz) {
    char *argv[4];
    char buf[256];
    argv[0] = "/bin/nv"; argv[1] = "get"; argv[2] = (char *)key; argv[3] = 0;
    if (run_capture(argv, buf, (int)sizeof(buf)) < 0) return -1;
    trim_eol(buf);
    if ((int)slen(buf) >= outsz) return -1;
    memcpy(out, buf, slen(buf) + 1);
    return 0;
}
int auth_ok(const char *client_ip) {
    char loginfo[32], ip[64], tm_s[32], card[8];
    long tm, now;
    if (nv_get("loginfo", loginfo, sizeof(loginfo)) < 0) return 0;
    if (nv_get("data_card", card, sizeof(card)) == 0 && seq(card, "1") == 0) return 1;
    if (seq(loginfo, "ok") != 0) return 0;
    if (nv_get("user_ip_addr", ip, sizeof(ip)) < 0) return 0;
    if (seq(ip, client_ip) != 0) return 0;
    if (nv_get("user_login_timemark", tm_s, sizeof(tm_s)) < 0) return 0;
    tm = parse_dec(tm_s);
    if (tm <= 0) return 0;
    now = sys_time();
    if (now - tm > 600) return 0;
    return 1;
}
