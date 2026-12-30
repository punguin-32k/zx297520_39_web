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

/* ---------- NIC config: ADB debug switch (vendor debug/user USB mode, no reboot) ---------- */
static int write_usb_attr(const char *name, const char *val) {
    char path[96], *p = path;
    p = append(p, "/sys/class/android_usb/android0/");
    p = append(p, name);
    *p = 0;
    return write_sysfs_str(path, val);
}

static int read_usb_functions(char *out, int outsz) {
    int n = read_file_all("/sys/class/android_usb/android0/functions", out, outsz);
    if (n < 0) return -1;
    trim_eol(out);
    return 0;
}

int read_usb_attr(const char *name, char *out, int outsz) {
    char path[96], *p = path;
    if (outsz <= 1) return -1;
    p = append(p, "/sys/class/android_usb/android0/");
    p = append(p, name);
    *p = 0;
    if (read_file_all(path, out, outsz) < 0) return -1;
    trim_eol(out);
    return 0;
}

int proc_running(const char *name) {
    int pid;
    char path[40], comm[32];
    for (pid = 1; pid < 8192; pid++) {
        char *p = path;
        p = append(p, "/proc/");
        p = append_int(p, pid);
        p = append(p, "/comm");
        *p = 0;
        if (read_file_all(path, comm, (int)sizeof(comm)) > 0) {
            trim_eol(comm);
            if (seq(comm, name) == 0) return 1;
        }
    }
    return 0;
}

static void run_sh_detach(const char *cmd) {
    char *argv[4];
    argv[0] = "/bin/sh"; argv[1] = "-c"; argv[2] = (char *)cmd; argv[3] = 0;
    run_simple(argv);
}

/* USB modes follow goahead zte_mgmt_set_devicemode debug_enable / usb_modetype:
 *   0=user (rndis), 1=debug (rndis,diag,adb,serial), 2=factory (only AT: serial,diag), 3=amt (serial,diag)
 * Runtime switch only (mirrors zte_ufi usb_enum_Debug/User/Factory/AmtProc sysfs config); NV is untouched. */
const char *nic_mode_name(int mode) {
    if (mode == 0) return "user";
    if (mode == 1) return "debug";
    if (mode == 2) return "factory";
    if (mode == 3) return "amt";
    return "unknown";
}

int nic_read_mode(int *mode, int *adb_on, char *funcs, int funcsz, char *em, int emsz) {
    int n;
    funcs[0] = 0;
    if (read_usb_functions(funcs, funcsz) < 0) return -1;
    if (adb_on) *adb_on = (sfind(funcs, "adb") >= 0) ? 1 : 0;
    em[0] = 0;
    n = read_file_all("/sys/class/android_usb/android0/usb_enum_mode", em, emsz);
    if (n > 0) trim_eol(em);
    if (n > 0 && em[0] && em[1] == 0 &&
        (em[0] == '0' || em[0] == '1' || em[0] == '2' || em[0] == '3')) {
        if (em[0] == '0') *mode = 1;
        else if (em[0] == '1') *mode = 0;
        else if (em[0] == '2') *mode = 2;
        else *mode = 3;
    } else if (sfind(funcs, "adb") >= 0) {
        *mode = 1;
    } else if (sfind(funcs, "rndis") >= 0) {
        *mode = 0;
    } else {
        *mode = 2;
    }
    return 0;
}

/* exact comma-separated token lookup: "ndis" must not match inside "rndis" */
static int func_token_has(const char *funcs, const char *name) {
    const char *p = funcs;
    int nlen = (int)slen(name);
    while (p && *p) {
        const char *e = p;
        while (*e && *e != ',') e++;
        if ((int)(e - p) == nlen && !memcmp(p, name, (unsigned)nlen)) return 1;
        p = *e ? e + 1 : 0;
    }
    return 0;
}

/* network function of the active composition: 0=rndis 1=ecm 2=mbim, -1=none */
int nic_net_from_funcs(const char *funcs) {
    if (func_token_has(funcs, "ecm")) return 1;
    if (func_token_has(funcs, "rndis")) return 0;
    if (func_token_has(funcs, "mbim")) return 2;
    return -1;
}

const char *nic_net_name(int net) {
    if (net == 1) return "ecm";
    if (net == 2) return "mbim";
    return "rndis";
}

/* select_type NV values understood by zte_ufi: select_ndis -> 255, select_rndis -> 0,
 * select_mbim -> 1 (there is no select_ecm; zte_ufi only picks ECM when host sysId != 0
 * or factory ro NV forcenetcard_type=force_ecm). */
int nic_net_from_nv(const char *sel) {
    if (seq(sel, "select_mbim") == 0) return 2;
    if (seq(sel, "select_ecm") == 0) return 1;
    return 0;
}

/* ECM has no NV value: fall back to select_rndis so a reboot returns to RNDIS */
const char *nic_net_nv_value(int net) {
    return (net == 2) ? "select_mbim" : "select_rndis";
}

int nic_read_select_type(char *out, int outsz) {
    out[0] = 0;
    if (nv_get("select_type", out, outsz) < 0) { out[0] = 0; return -1; }
    return 0;
}

static int nic_write_select_type(int net) {
    char arg[40], *p = arg;
    char *argv[4];
    char out[128];
    p = append(p, "select_type=");
    p = append(p, nic_net_nv_value(net));
    *p = 0;
    argv[0] = "/bin/nv"; argv[1] = "set"; argv[2] = arg; argv[3] = 0;
    if (run_capture(argv, out, (int)sizeof(out)) < 0) return -1;
    argv[1] = "save"; argv[2] = 0;
    if (run_capture(argv, out, (int)sizeof(out)) < 0) return -1;
    return 0;
}

void adb_apply_mode(int mode) {
    char sel[32], funcs[40], *fp;
    int net = 0;
    {
        char msg[64], *mp = msg;
        mp = append(mp, "[z39webd] nic mode -> ");
        mp = append(mp, nic_mode_name(mode));
        mp = append(mp, "\n");
        *mp = 0;
        logmsg(msg);
    }
    if (nic_read_select_type(sel, (int)sizeof(sel)) == 0) net = nic_net_from_nv(sel);
    if (mode == 1) {
        fp = funcs;
        fp = append(fp, nic_net_name(net));
        fp = append(fp, ",diag,adb,serial");
        *fp = 0;
        write_usb_attr("enable", "0");
        write_usb_attr("usb_enum_mode", "0");
        write_usb_attr("f_serial/instances_serial", "2");
        write_usb_attr("f_acm/instances", "1");
        write_usb_attr("bmAttributes", net == 2 ? "224" : "192");
        write_usb_attr("functions", funcs);
        write_usb_attr("idVendor", "19d2");
        write_usb_attr("idProduct", net == 2 ? "ff00" : "0581");
        sys_sleep1();
        write_usb_attr("enable", "1");
        sys_sleep1();
        if (!proc_running("adbd")) run_sh_detach("adbd >/dev/null 2>&1 < /dev/null &");
    } else if (mode == 0) {
        run_sh_detach("killall adbd >/dev/null 2>&1");
        write_usb_attr("enable", "0");
        write_usb_attr("usb_enum_mode", "1");
        write_usb_attr("bmAttributes", net == 2 ? "224" : "192");
        write_usb_attr("functions", nic_net_name(net));
        write_usb_attr("idVendor", "19d2");
        write_usb_attr("idProduct", net == 2 ? "ff00" : "1557");
        sys_sleep1();
        write_usb_attr("enable", "1");
        sys_sleep1();
    } else if (mode == 2) {
        run_sh_detach("killall adbd >/dev/null 2>&1");
        write_usb_attr("enable", "0");
        write_usb_attr("usb_enum_mode", "2");
        write_usb_attr("f_serial/instances_serial", "1");
        write_usb_attr("bmAttributes", "192");
        write_usb_attr("functions", "serial,diag");
        write_usb_attr("idVendor", "19d2");
        write_usb_attr("idProduct", "0534");
        sys_sleep1();
        write_usb_attr("enable", "1");
        sys_sleep1();
    } else if (mode == 3) {
        run_sh_detach("killall adbd >/dev/null 2>&1");
        write_usb_attr("enable", "0");
        write_usb_attr("usb_enum_mode", "3");
        write_usb_attr("f_serial/instances_serial", "2");
        write_usb_attr("bmAttributes", "192");
        write_usb_attr("functions", "serial,diag");
        write_usb_attr("idVendor", "19d2");
        write_usb_attr("idProduct", "0201");
        sys_sleep1();
        write_usb_attr("enable", "1");
        sys_sleep1();
    }
}

/* Common functions exposed to the web UI: network (rndis/ecm/mbim via NIC type) / diag / serial /
 * acm / adb (adb is selectable).  mass_storage/CDROM is not exposed (storage does not fit this
 * device).  NDIS is a Windows-only alternate enumeration in zte_ufi; the kernel has no f_ndis,
 * so RNDIS is the Windows network function and no separate NDIS switch is offered.
 * mode decides usb_enum_mode/idProduct (0=user,1=debug,2=factory,3=amt); functions come from the
 * web checkboxes with "rndis" replaced by the selected network type (e.g. "mbim,diag,adb,serial"). */
int nic_funcs_is_custom(const char *funcs) {
    int i;
    char b[32], *p;
    if (seq(funcs, "serial,diag") == 0) return 0;
    for (i = 0; i < 3; i++) {
        const char *n = nic_net_name(i);
        p = b;
        p = append(p, n);
        *p = 0;
        if (seq(funcs, b) == 0) return 0;
        p = append(p, ",diag,adb,serial");
        *p = 0;
        if (seq(funcs, b) == 0) return 0;
    }
    return 1;
}

void adb_apply_all(int mode, const char *want, int net) {
    char msg[192], *mp = msg;
    int has_mbim = func_token_has(want, "mbim") ? 1 : 0;
    mp = append(mp, "[z39webd] nic apply mode=");
    mp = append_int(mp, mode);
    mp = append(mp, " net=");
    mp = append(mp, nic_net_name(net));
    mp = append(mp, " funcs=");
    mp = append(mp, want);
    mp = append(mp, "\n");
    *mp = 0;
    logmsg(msg);
    if (nic_write_select_type(net) != 0) logmsg("[z39webd] nv set select_type failed\n");
    write_usb_attr("enable", "0");
    if (mode == 0) {
        write_usb_attr("usb_enum_mode", "1");
        write_usb_attr("idProduct", has_mbim ? "ff00" : "1557");
    } else if (mode == 1) {
        write_usb_attr("usb_enum_mode", "0");
        write_usb_attr("idProduct", has_mbim ? "ff00" : "0581");
    } else if (mode == 2) {
        write_usb_attr("usb_enum_mode", "2");
        write_usb_attr("idProduct", "0534");
    } else {
        write_usb_attr("usb_enum_mode", "3");
        write_usb_attr("idProduct", "0201");
    }
    write_usb_attr("bmAttributes", has_mbim ? "224" : "192");
    write_usb_attr("f_serial/instances_serial", "2");
    write_usb_attr("f_acm/instances", "1");
    write_usb_attr("functions", want);
    write_usb_attr("idVendor", "19d2");
    sys_sleep1();
    write_usb_attr("enable", "1");
    sys_sleep1();
    if (sfind(want, "adb") >= 0) {
        if (!proc_running("adbd")) run_sh_detach("adbd >/dev/null 2>&1 < /dev/null &");
    } else {
        run_sh_detach("killall adbd >/dev/null 2>&1");
    }
}

/* ---------- adbd control: process switch + wireless ADB TCP port NV ---------- */
/* wireless ADB is controlled by the two ZXIC/Android adbd TCP port NV keys:
 * enabled -> both hold the port number, disabled -> both cleared (empty). */
int adbd_wireless_read(char *svc, int svcsz, char *pers, int perssz) {
    svc[0] = 0;
    pers[0] = 0;
    if (nv_get("service.adb.tcp.port", svc, svcsz) != 0) svc[0] = 0;
    if (nv_get("persist.adb.tcp.port", pers, perssz) != 0) pers[0] = 0;
    trim_eol(svc);
    trim_eol(pers);
    return 0;
}

static int adbd_nv_set(const char *key, const char *val) {
    char arg[96], *p = arg;
    char out[128];
    char *argv[4];
    p = append(p, key);
    *p++ = '=';
    p = append(p, val ? val : "");
    *p = 0;
    argv[0] = "/bin/nv"; argv[1] = "set"; argv[2] = arg; argv[3] = 0;
    return run_capture(argv, out, (int)sizeof(out)) < 0 ? -1 : 0;
}

int adbd_wireless_set(int enabled, int port) {
    char val[16], *p = val;
    char out[128];
    char *argv[4];
    if (enabled) { p = append_int(p, port); *p = 0; }
    else val[0] = 0;
    if (adbd_nv_set("service.adb.tcp.port", val) != 0) return -1;
    if (adbd_nv_set("persist.adb.tcp.port", val) != 0) return -1;
    argv[0] = "/bin/nv"; argv[1] = "save"; argv[2] = 0;
    if (run_capture(argv, out, (int)sizeof(out)) < 0) return -1;
    return 0;
}

/* killall adbd then start adbd through a detached child shell (`sh -c 'adbd &'`)
 * so the daemon never blocks or holds adbd's stdio */
void adbd_restart(int start) {
    if (start) run_sh_detach("killall adbd >/dev/null 2>&1; sh -c 'adbd >/dev/null 2>&1 </dev/null &'");
    else run_sh_detach("killall adbd >/dev/null 2>&1");
}
