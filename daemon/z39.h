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
/* z39.h — shared declarations for z39webd (ZX297520 / MZ805 helper daemon) */
#ifndef Z39_H
#define Z39_H

typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;
typedef signed long s32;

extern long syscall6(long n, long a, long b, long c, long d, long e, long f);

#define SYS_exit    1
#define SYS_fork    2
#define SYS_read    3
#define SYS_write   4
#define SYS_open    5
#define SYS_close   6
#define SYS_execve  11
#define SYS_unlink  10
#define SYS_rename  38
#define SYS_gettimeofday 78
#define SYS_mknod   14
#define SYS_pipe    42
#define SYS_dup2    63
#define SYS_ioctl   54
#define SYS_wait4   114
#define SYS_kill    37
#define SYS_setpgid 57
#define SYS_poll    168
#define SYS_socket  281
#define SYS_bind    282
#define SYS_listen  284
#define SYS_accept  285
#define SYS_recv    291
#define SYS_setsockopt 294
#define SYS_nanosleep 162
#define SYS_flock   143
#define SYS_getpid  20
#define SYS_gettid  224
#define SYS_msgsnd  301
#define SYS_msgrcv  302
#define SYS_msgget  303
#define SYS_msgctl  304

#define O_RDWR 2
#define AF_INET 2
#define SOCK_STREAM 1
#define SO_REUSEADDR 2
#define LOCK_EX 2
#define LOCK_NB 4

#define Z39_VERSION "1.0.3"
#define Z39_PROJECT_URL "https://github.com/punguin-32k/zx297520_39_web"
#define Z39_BANNER "zx297520_39_webd By punguin-32k"

#define CMD_TIMEOUT_SEC 5

#define NB_CACHE_PATH "/tmp/zte39_nb.json"
#define NB_TMP_PATH   "/tmp/zte39_nb.tmp"
#define NB_STATE_PATH "/tmp/zte39_nb.state"
#define NB_HIST_PATH  "/tmp/zte39_nb.hist"

#define DBG_OUT_MAX 8192
#define DBG_JSON_MAX (DBG_OUT_MAX * 6 + 256)
#define DBG_SHELL_TIMEOUT 15
#define DBG_AT_TIMEOUT 10

#define LP_CONF_PATH   "/etc_rw/z39web_login.conf"
#define LP_CONF_TMP    "/etc_rw/z39web_login.tmp"
#define LP_AVATAR_PATH "/etc_rw/z39web_avatar"
#define LP_AVATAR_TMP  "/etc_rw/z39web_avatar.tmp"
#define LP_AVATAR_MAX  (200 * 1024)
#define LP_BG_PATH     "/etc_rw/z39web_bg"
#define LP_BG_TMP      "/etc_rw/z39web_bg.tmp"
#define LP_BG_MAX      (320 * 1024)

struct sockaddr_in { u16 family; u16 port; u32 addr; u8 pad[8]; };
struct lp_config {
    char user[64];
    char mate[64];
    char hint1[192];
    char hint2[192];
    char theme[8];
    int stripes;
};
struct dbg_pollfd { int fd; short events; short revents; };

/* util.c */
long sc6(long n, long a, long b, long c, long d, long e, long f);
void sys_exit(int c);
int sys_open(const char *p, int flags);
int sys_close(int fd);
long sys_read(int fd, void *b, unsigned n);
long sys_write(int fd, const void *b, unsigned n);
int sys_ioctl(int fd, unsigned req, unsigned arg);
int sys_mknod(const char *p, unsigned mode, unsigned dev);
long sys_time(void);
void sys_sleep_ms(int ms);
void sys_sleep1(void);
int sys_unlink(const char *p);
int sys_rename(const char *o, const char *n);
int sys_kill(int pid, int sig);
int sys_flock(int fd, int op);
void *memset(void *d, int c, unsigned n);
void *memcpy(void *d, const void *s, unsigned n);
int memcmp(const void *a, const void *b, unsigned n);
unsigned slen(const char *s);
int seq(const char *a, const char *b);
int sstarts(const char *s, const char *p);
int sfind(const char *s, const char *p);
int is_digit(char c);
char *append(char *p, const char *s);
char *append_digits(char *p, const char *s, unsigned n);
char *append_int(char *p, int v);
void logmsg(const char *s);
int read_file_all(const char *path, char *buf, int maxn);
int write_file_all(const char *path, const char *data, int len);
void trim_eol(char *s);
long parse_dec(const char *s);
char *append_json_esc(char *p, const char *s);
int digits_only(const char *s, int minlen, int maxlen);
int hex_val(char c);
int get_param(const char *src, const char *key, char *out, int outsz);
int all_digits_len(const char *s, int n);
int is_alnum(char c);
int all_alnum_len(const char *s, int n);
int write_sysfs_str(const char *path, const char *val);
int strncasecmp_ascii(const char *a, const char *b, int n);

/* proc.c */
int run_capture_timed(char *const argv[], char *out, int outsz, int timeout_sec,
                      int *truncated, int *timedout, int close_fd);
int run_capture(char *const argv[], char *out, int outsz);
int run_simple(char *const argv[]);
int at_request(const char *cmd, char *out, int outsz, int timeout_sec);
int at_request_timed(const char *cmd, char *out, int outsz, int timeout_sec, int *truncated, int *timedout);
#define AT_IPC_KEY_BASE 4402
#define AT_IPC_KEY_MAX  4659
#define AT_IPC_QKEY     4111

/* auth.c */
#define AUTH_TIMEOUT_SEC 600
#define AUTH_MAX_FAIL 5
#define AUTH_LOCK_SEC 300
int nv_get(const char *key, char *out, int outsz);
int auth_peek(const char *client_ip);
int auth_ok(const char *client_ip);
int auth_verify_password(const char *password);
int auth_login_attempts(void);
int auth_lock_left(long now);
int auth_login_lock_time(long now);
int auth_login_guard(long now, int *attempts_left, int *lock_left);
int auth_login_failed(void);
int auth_login_session(const char *ip, long now);
void auth_logout_session(void);

/* web.c */
void web_set_root(const char *dir);
const char *web_get_root(void);
int web_serve_static(int fd, const char *path, int is_head);

/* baseband.c */
int is_remo(void);
int normalize_mac(const char *in, char *out, int outsz);
int read_mac(int idx, char *out, int outsz);
int write_mac(int idx, const char *mac);
int read_sn(char *out, int outsz);
int read_imei(char *out, int outsz);
int write_sn(const char *sn);
int write_imei(const char *imei);

/* band.c */
int read_at_value(const char *cmd, const char *prefix, char *out, int outsz);
int read_band_all(char *support, int ssz, char *locked, int lsz, char *reside, int rsz);
int parse_band_list(const char *list, int *w, int nw);
int write_band_lock(const int *w, int nw);
void ensure_emsci_on(void);
int reset_modem(void);

/* cell.c */
extern char g_nb_cache[8192];
int read_cell_status(char *cpin, int cpin_sz, char *lc_state, int lcs_sz,
                     char *lock_set, int ls_sz, char *band, int b_sz,
                     char *arfcn, int a_sz, char *pci, int p_sz,
                     char *nettype, int nt_sz, char *ci, int ci_sz);
int write_cell_control(const char *lc, const char *arfcn, const char *pci);
void nb_start_scan(long now, int cfd);
int nb_scan_active(long now, long *start_ts);
long nb_read_hist(void);

/* debug.c */
extern char g_dbg_out[DBG_OUT_MAX];
extern char g_dbg_json[DBG_JSON_MAX];
void clean_at_output(char *buf);

/* nic.c */
const char *nic_mode_name(int mode);
int nic_read_mode(int *mode, int *adb_on, char *funcs, int funcsz, char *em, int emsz);
int read_usb_attr(const char *name, char *out, int outsz);
int proc_running(const char *name);
const char *nic_net_name(int net);
int nic_net_from_funcs(const char *funcs);
int nic_net_from_nv(const char *sel);
const char *nic_net_nv_value(int net);
int nic_read_select_type(char *out, int outsz);
int nic_funcs_is_custom(const char *funcs);
void adb_apply_mode(int mode);
void adb_apply_all(int mode, const char *want, int net);
int adbd_wireless_read(char *svc, int svcsz, char *pers, int perssz);
int adbd_wireless_set(int enabled, int port);
void adbd_restart(int start);

/* loginpage.c */
void lp_strcpy(char *dst, int dstsz, const char *src);
void lp_trim_text(char *s);
int lp_text_valid(const char *s, int maxbytes, int allow_empty);
int lp_theme_valid(const char *s);
void lp_theme_normalize(char *s);
void lp_config_defaults(struct lp_config *c);
void lp_config_load(struct lp_config *c);
int lp_config_save(const struct lp_config *c);
int lp_has_avatar(void);
int lp_avatar_store_body(int cfd, const char *first, int firstlen, int total);
void lp_avatar_remove(void);
int lp_avatar_serve(int fd);
int lp_has_bg(void);
int lp_bg_store_body(int cfd, const char *first, int firstlen, int total);
void lp_bg_remove(void);
int lp_bg_serve(int fd);

/* optimize.c */
int optimize_valid(const char *profile);
int optimize_apply(const char *profile);
const char *optimize_active(void);

/* ttl.c */
int ttl_read(int *ttl);
int ttl_apply(int ttl);
int ttl_boot_apply(void);

/* remote.c */
#define REMOTE_MODE_NONE 0
#define REMOTE_MODE_SZXF 1
#define REMOTE_MODE_REMO 2
#define REMOTE_MODE_QRZL 3
#define REMOTE_MODE_ALK 4
#define REMOTE_REMO_GEN_A 1
#define REMOTE_REMO_GEN_B 2
#define REMOTE_REMO_GEN_C 3

/* QRZL cloud-control binary capabilities (which qrzl_* / vsim_* NV keys the
 * installed qrzl_app or qrzl_vsim binary actually reads). */
struct qrzl_caps {
    int proto;
    int http_type;
    int http_path;
    int http_interval;
    int http_cs;
    int mqtt_type;
    int mqtt_srv;
    int vsim;
    int auth;
    int disconn;
    int limit;
    int band;
    int ota_url;
};

/* QRZL settings passed to remote_qrzl_set(); NULL fields are left untouched. */
struct qrzl_set {
    const char *enabled;
    const char *protocol_type;
    const char *http_request_type;
    const char *http_path;
    const char *request_interval;
    const char *http_cs_result_path;
    const char *mqtt_type;
    const char *mqtt_server;
    const char *mqtt_username;
    const char *mqtt_password;
    const char *vsim_cloud_ip;
    const char *vsim_cloud_port;
    const char *authentic_switch;
    const char *user_net_disconnect;
    const char *lte_band_auto_switch;
    const char *limit_down_speed;
    const char *limit_up_speed;
    const char *ota_check_url;
};

/* ALK cloud-control (iccid_check) settings. Two variants exist:
 * NV-configured (alk_serverhost / alk_serverport / alk_servertport /
 * alk_serverpath1..9 in the ro NV namespace, e.g. MZ803 v2.1) and hard-coded
 * (server URL and credentials compiled into iccid_check, e.g. MZ803 V3.0).
 * The cap array is indexed like ALK_SERVER_KEYS in remote.c:
 * 0 serverhost, 1 serverport, 2 servertport, 3..11 serverpath1..9. */
struct alk_caps {
    int serverhost;
    int serverport;
    int servertport;
    int serverpath[9];
};
struct alk_set {
    const char *enabled;
    const char *serverhost;
    const char *serverport;
    const char *servertport;
    const char *serverpath[9];
};
int remote_mode(void);
const char *remote_mode_name(void);
int remote_available(void);
void remote_boot_adopt(void);
int remote_probe(char *psline, int psz, int *pid);
int remote_set_all(const char *enabled, const char *name, const char *uri, const char *port);
int remote_remo_available(void);
int remote_remo_gen(void);
const char *remote_remo_gen_name(void);
int remote_remo_enabled(void);
int remote_remo_dm_running(int *pid, char *psline, int psz);
int remote_remo_proc_log(char *out, int maxn);
int remote_remo_set(const char *enabled, const char *name, const char *uri, const char *port);
int remote_mqtt_available(void);
const char *remote_mqtt_client_path(void);
int remote_mqtt_enabled(void);
int remote_mqtt_running(int *pid, char *psline, int psz);
int remote_mqtt_set(const char *enabled, const char *host, const char *port, const char *username, const char *password, const char *report_time, const char *table_first, const char *table_loop);
int remote_mqtt_proc_log(char *out, int maxn);
int remote_auth_available(void);
const char *remote_auth_client_path(void);
int remote_auth_enabled(void);
void remote_auth_slot(char *out, int outsz);
void remote_auth_whitelist_key(char *out, int outsz);
int remote_auth_running(int *pid, char *psline, int psz);
int remote_auth_set(const char *enabled, const char *host, const char *path, const char *whitelist);
int remote_auth_proc_log(char *out, int maxn);
int remote_fota_available(void);
const char *remote_fota_client_path(void);
int remote_fota_running(int *pid, char *psline, int psz);
int remote_fota_set(const char *host, const char *port, const char *update_mode, const char *interval_day, const char *allow_roaming);
int remote_fota_proc_log(char *out, int maxn);
int remote_qrzl_available(void);
const char *remote_qrzl_prog_path(void);
int remote_qrzl_is_vsim(void);
void remote_qrzl_caps(struct qrzl_caps *c);
int remote_qrzl_running(int *pid, char *psline, int psz);
int remote_qrzl_enabled_state(void);
int remote_qrzl_set(const struct qrzl_set *s);
void remote_qrzl_proc_log(char *out, int maxn);
void remote_qrzl_json(char *out, int maxn);
int remote_alk_available(void);
const char *remote_alk_prog_path(void);
int remote_alk_is_nv(void);
void remote_alk_caps(struct alk_caps *c);
int remote_alk_running(int *pid, char *psline, int psz);
int remote_alk_enabled_state(void);
int remote_alk_set(const struct alk_set *s);
void remote_alk_proc_log(char *out, int maxn);
void remote_alk_json(char *out, int maxn);

/* tm.c */
void tm_supervise_main(void);
int tm_start(void);
int tm_wait_gone(int pid, int ms);
int tm_pid_alive(int pid);
int tm_log_tail(char *out, int maxn);
int tm_stop(const char *psline, int psz, int *pid_out);
int tm_starting(void);

/* http.c */
u16 htons16(u16 v);
void send_json(int fd, int code, const char *body);
void send_binary(int fd, const char *ctype, const char *data, unsigned len);
void send_204(int fd);
void send_err(int fd, const char *err);

/* routes.c */
void handle_client(int cfd, const char *client_ip);

/* update.c */
#define Z39_UPDATE_VERSION_URL "https://raw.githubusercontent.com/punguin-32k/zx297520_39_web/Build/version"
int update_trigger_check(void);
void update_tick(void);
const char *update_status_json(void);
int update_cli_fetch(const char *url, const char *dest);

/* main.c */
extern int g_listen_fd;
extern int g_lock_fd;

#endif
