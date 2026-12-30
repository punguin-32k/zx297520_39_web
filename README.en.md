# z39webd — ZX297520 39-port backend and Web extensions

[简体中文](README.md) | **English**

`z39webd` is a dependency-free static ARM Linux ELF backend for the ZTE ZXIC ZX297520 family (Linux 3.4 ARM; tested on MZ805, F231 and similar models). It listens on TCP `0.0.0.0:39` and exposes JSON-over-HTTP APIs that complement the stock web UI: baseband information read/write, TTL setting, band lock, cell lock and neighbor scan, AT/shell debugging, USB NIC configuration, remote control configuration (szxf / REMO DM / REMO MQTT) and login-page settings for the standalone web console.

This repository also contains:

- **`daemon/`** — `z39webd` backend source (C, freestanding, no libc dependency)
- **`web/console/`** — original standalone web console “ZX297520 控制台” (vanilla HTML/CSS/JS)
- **`web/hook/`** — external hook package for the stock ZTE web UI (module settings / band lock / cell lock / command debug / NIC config / remote control (DM connection + MQTT connection))
- **`installer/`** — Windows 7+ (.NET Framework 3.5) graphical/CLI installer
- **`docs/`** — technical documents

> The modified stock web frontend (HTML/JS/i18n assets under `/etc_ro/web`, derived from ZTE firmware) involves ZTE copyright and is not included here; it is kept separately.

## Repository layout

```text
.
├─ daemon/                    # z39webd backend source (C)
├─ web/
│  ├─ console/                # standalone web console “ZX297520 控制台”
│  └─ hook/                   # stock ZTE web hook package (js/z39ext, subpg/z39ext, tmpl/z39ext, install_hook.py)
├─ installer/                 # Windows installer project
│  ├─ src/Z39WebInstaller.cs  # WinForms UI and CLI
│  ├─ src/BuildInfo.g.cs      # generated from root version by build.sh
│  ├─ build.sh                # reads version, builds and assembles dist/ (payload, adb, etc.)
│  └─ README.md               # installer details
├─ docs/                      # technical docs
├─ build.sh / Makefile        # backend build scripts, output build/z39webd
├─ version                    # project/installer version (extensionless, e.g. 1.0.2)
├─ README.md / README.en.md
└─ LICENSE                    # GNU Affero General Public License v3.0 full license text
```

## Features

- **Baseband**: read/write SN, IMEI, Wi-Fi MAC, LAN MAC (IMEI uses `/dev/cpnv` + nvrofs remount); SN / Wi-Fi MAC / LAN MAC use an NV-first, AT-fallback strategy: SN reads NV `remo_board_sn`/`remo_sn`/`sn` then falls back to `AT+BOARDNUM?`; Wi-Fi MAC reads NV `remo_wifi_mac`/`wifi_mac`/`m_wifi_mac` then falls back to `AT+MAC?`/`AT+RWIFIMAC?`; LAN MAC reads NV `remo_lan_mac`/`lan_mac` etc. then falls back to `AT+MAC2?` (and to `wifi_mac` when there is no separate LAN MAC, e.g. REMO br0). Write strategy: on REMO, SN is written to nvro item 60 (same item as `AT+MSN=`, reloaded into `remo_board_sn` by `zte_ufi` at boot) and synced to NV `remo_board_sn`/`remo_sn`; IMEI is written to nvro item 0 and synced to NV `imei`; MACs write `AT+MAC=`/`AT+MAC2=` (nvro items 124/704), NV `wifi_mac`/`m_wifi_mac` (colon format) and the two-line `/etc_rw/wifimac` file (line 1 Wi-Fi MAC, line 2 second MAC; with only one line the ssv6x5x driver falls back to `00:33:33:33:33:33`); reboot applies the changes
- **TTL**: read/set the outgoing TTL (1-255, typically 32/64/65/128); writes NV `ttl_value` and persists to `/etc_rw/z39web_ttl`, applies `ip_default_ttl` and the `iptables mangle` TTL rules immediately (br0→ttl, wan1/eth0/wlan0-vxd→ttl+1), and re-applies them on z39webd startup
- **Remote control config (szxf / REMO DM / REMO MQTT)**: on the REMO backend the page main title is "DM connection" (szxf keeps "Remote control"; the sidebar label is unchanged), and when a REMO MQTT client is detected an "MQTT connection" section is appended to the same page. `z39webd` selects the backend from the `-o` profile (`-o szxf` for szxf, `-o remo` for REMO DM with automatic firmware-generation detection, or `-o remo-a` / `remo-b` / `remo-c` to force the early / middle / late generation; without one of these profiles the endpoints return `not_supported` and the pages hide the entry); `GET /optimize/status` reports `profile`/`remote` (`"szxf"` / `"remo"` / `""`; with a forced generation `profile` is `remo-a|b|c` and `remote` stays `"remo"`), and both web UIs show or hide the entry accordingly:
  - **szxf (`-o szxf`)**: only available when `z39webd` runs with `-o szxf`; reads/writes NV `terminal_mgmt_enable` (enable the remote-control daemon), `TM_SERVER_NAME` (server domain), `URI_FIELD` (server URI) and `TM_SERVER_PORT` (server port); saving immediately starts/stops `/bin/terminal_mgmt` according to the enable flag (no reboot needed; at boot it still starts automatically from NV); the top “Program status” row checks whether `/bin/terminal_mgmt` exists (“Remote control program available, remote control is supported” when present, “Remote control file not found” otherwise); run state is Not running / Starting (3-second startup grace) / Running|PID xxxx with the `ps` line shown inside the status area; the daemon's stdout/stderr is captured through a pty (last 64 KB kept in `/tmp/terminal_mgmt.log`, API returns the last 4 KB) and shown in the “Output” box on the page.
  - **REMO DM (`-o remo` / `remo-a|b|c`)**: only available when `z39webd` runs with `-o remo` (or `remo-a/b/c`; the installer appends `-o remo` automatically); reads/writes NV `remo_dm_switch` (enable DM, 1 = on / 0 = off), `remo_dm_request_host` (DM server domain), `remo_dm_request_path` (DM server path) and `remo_dm_request_port` (DM server port; all three may be empty); the host service is probed under `/sbin|/bin` as `zte_ufi` / `zte_mifi` / `zte_cpe` / `zte_dm`, and the external DM program `/mnt/userdata/bin/remo_dm_main` is supported as well. Three firmware generations are detected automatically from host binary markers (`/remote/status` returns `"gen":"a|b|c"`) and saving/state adapt accordingly: early (REMO-A, `zte_ufi` with `[REMO_dm]` logs and no `remo_dm_switch` reference): at boot it reads `remo_dm_main_enable` and starts DM unless the value is `1` (default 0 means running), saving writes `remo_dm_switch=1/0` plus `remo_dm_main_enable=0/1` (0 on enable, 1 on disable), run state uses the key-5468 queue in `/proc/sysvipc/msg` plus the host process; middle (REMO-B, `zte_mifi` + `libremo_*` + `/bin/remo_fota_se`, contains `dm switch is off`): the entry is still gated by `remo_dm_main_enable != "1"`, and the DM main loop additionally stops when `remo_dm_switch == "0"` (`[remo_dm] ... dm switch is off`), while an empty/missing switch means running; saving writes `remo_dm_switch=1/0`, `remo_dm_main_enable=0` and host/path/port, queue key 5469; late (REMO-C, `zte_mifi` + `/bin/guanghetong_ftse`, `[GUANGHETONG]` DM logs): the entry is still gated by `remo_dm_main_enable != "1"`, but the main loop reads `remo_dm_switch` and ignores it (writing 0 does not stop DM); reporting is blocked only when `remo_dm_disable == "1"`; server address init requires all of host/path/port non-empty and `zte_wifi_pwd == MD5("xinxun"+host+"xinxun"+path+"xinxun"+port+"566")` (32 uppercase hex chars), otherwise the firmware silently falls back to its built-in server (host/path/port 80) — the resistance against disabling the external server; saving therefore writes `remo_dm_switch=1/0`, `remo_dm_main_enable` (on enable: 1 only when `/etc/rc` has an external launcher and `remo_dm_main` exists, else 0; on disable: 1 when `/etc/rc` has no external launcher so the built-in DM thread is skipped, else 0 with `remo_dm_disable=1` blocking reporting), `remo_dm_disable=0/1` (0 on enable, 1 on disable), host/path/port, the computed `zte_wifi_pwd` when all three are non-empty, and mirrors switch/host/path/port to `/etc_rw/func_nv/`; queue key 5469; late variants without a built-in DM engine (e.g. MZ32W mqtt) only report running when the external `remo_dm_main` process is alive. All generations take effect after a device reboot; the “Runtime log” row below the status is a /proc snapshot (`/proc/<pid>/cmdline`, selected `status` fields, `wchan`, `task/*/comm` thread list and the matching `/proc/sysvipc/msg` queue line); run state is decided strictly by the generation's queue in `/proc/sysvipc/msg` (5468 for A, 5469 for B/C; external DM also by the `remo_dm_main` process), not merely by a live `zte_ufi`/`zte_mifi` process; not running is green and running is red. “Program status” shows “DM service available (early/middle/late REMO-X)” or “DM service not found; this firmware does not support DM” depending on whether the host/external DM program exists. Warning: connecting the device to an external server carries security and privacy risks — the operator may issue custom rate-limit commands, remote shell, or obtain location data (turning the MiFi into a tracker); only use trusted servers and enable with care.
  - **REMO MQTT (appended to the same page as "MQTT connection" when detected)**: detected when any of `/bin|/mnt/userdata/bin|/sbin|/usr/bin` contains `remo_mqtt_dev` / `remo_mqtt` / `xinxun_mqtt_gxyd` / `xinxun_mqtt_dev_JD` / `xinxun_mqtt_dev_onenet` / `xinxun_mqtt_dev_zk` / `xinxun_mqtt_dev_zk021` / `ght_mqtt_dev_xxzl` / `ctiot_mqtt_client`, or `/lib|/usr/lib/libmqtt_client.so` exists (MZ32W mqtt has `/bin/remo_mqtt_dev` 26300B and `/lib/libmqtt_client.so`). When not detected the section stays hidden and `/remote/mqtt/status` returns `available:false`; `GET /remote/status` gains `"mqtt":true|false`. Reads/writes NV `remo_mqtt_request_host` (1-63 bytes), `remo_mqtt_request_port` (1-65535, default 1883), `remo_mqtt_request_username` (1-63 bytes), `remo_mqtt_request_password` (1-255 bytes), `remo_mqtt_report_time` (10-29999999, default 300), `remo_mqtt_table_first` / `remo_mqtt_table_loop` (comma-separated numbers 1-45, at most 127 bytes; the client reads into a 128-byte buffer). `remo_mqtt_dev` reads NV only at startup (empty host/port/username/password fall back to built-in `n68cd131.cn-shenzhen.emqx.cloud` / `11735` / `remo` / `123456`) and uses `$dev/<imei>/report|get|set|get_reply|set_reply`; after saving, z39webd stops and restarts the client so the new NV takes effect immediately (and runs `nv save`). Note that the stock `/etc/rc` starts `/bin/remo_mqtt_dev` unconditionally when `remo_mqtt_dev_enable != "1"`, while writing `1` makes it check `/mnt/userdata/bin/remo_mqtt_dev` and reset the key, save and reboot when missing (`remo_mqtt_enable=1` likewise checks `/mnt/userdata/bin/remo_mqtt` and resets/reboots), so those two NV keys are never written as an on/off switch. The on/off choice is stored in `/etc_rw/z39_mqtt.conf` (`enabled=1/0`, default 1 = stock running); disabling stops the client immediately and z39webd also stops the stock-started client shortly after boot. The runtime log is a /proc snapshot: process cmdline, key status fields, wchan (empty if not exported), threads, up to 40 lines of `/proc/<pid>/fd` (including `/dev/logcat_printf` and sockets), TCP/TCP6 rows matching the configured port in `/proc/net/tcp`/`tcp6`, and `/dev/logcat_printf` device info. Warning: the MQTT channel lets the server issue rate-limit, SMS, VPN, whitelist, reboot/shutdown and factory-reset commands; use only trusted servers and enable with care.
- **Band lock**: read supported/locked/resident bands, write `AT+ZLTEBAND` with readback verification and `CFUN=0/1` reset
- **Cell lock**: read current cell and lock state, lock/unlock with `AT+ZLTELC` and readback verification
- **Neighbor cells**: one-shot `AT+ZSCISCAN=?` trigger, low-rate `AT+ZNCELLINFO?` polling (2 s, max 60 s), cached JSON and smoothed duration estimate
- **Command debug**: `/debug/at` (z39webd's built-in AT bridge talks to farps directly over SysV message queues; no `/bin/gsmtty` or `libatutils.so` dependency) and `/debug/shell` (`/bin/sh -c`, with timeout and output cap)
- **NIC config**: USB mode (user/debug/factory/amt), function combination (network/DIAG/ADB/SERIAL/ACM) and NIC type (RNDIS/ECM/MBIM, writes NV `select_type` + re-enumerates immediately)
- **Standalone web console**: `web/console/` (vanilla HTML/CSS/JS, no external dependencies, layout F dark-teal sidebar with configurable `#39C5BB` theme color), served directly by `z39webd` on its listening port; login with the device admin password is required first (login page shares the NV login state with the stock web UI and supports configurable greeting/hint/avatar and login-page background, with images auto-compressed in the browser before upload), with pages for module settings (模组设置), band lock, cell lock/neighbors, command debug, NIC config, remote control config (shown when szxf or REMO DM/MQTT is available, with DM connection + MQTT connection), login-page management and about (field order and help texts follow the modified stock web pages)
- **Runtime web optimization (`-o/--optimize <profile>`)**: at startup sets the selected SDK's stock web feature switches to 0 via `/bin/nv set` (`szxf`: `band_select_enable=0`, `cstm_webui_bandselect=0`, `cstm_webui_imei=0`, `cstm_webui_ttl=0`, disabling the stock band selection, IMEI editor and TTL setting); with `web/hook/` installed the stock AT command box and the remaining 「频段选择」 sidebar links are hidden as well
- **CLI extensions**: GNU-style short/long options (`--help`, `--version`, `--port`, `--s/--serve`, `--optimize`, `--ignore-lock`, `--lock-file`) and a single-instance file lock
- Every external command has a 5 s timeout and kills its process group; AT requests also time out and reclaim their message queue, so a hung child never blocks the single-threaded server

## Modules

### Backend (daemon/)

| File | Responsibility |
|---|---|
| `daemon/z39.h` | Shared types, syscall numbers, structs and cross-module declarations |
| `daemon/util.c` | Raw syscall wrappers, memory/string/path helpers, JSON escaping, parameter parsing |
| `daemon/proc.c` | Child process execution and output capture (timeout, output cap, process-group kill) |
| `daemon/auth.c` | Authentication reusing the stock goahead NV login state |
| `daemon/baseband.c` | SN/IMEI/MAC read/write, `/dev/cpnv` and nvrofs handling |
| `daemon/band.c` | AT helpers and band lock |
| `daemon/cell.c` | Cell lock, background neighbor scan and cache |
| `daemon/debug.c` | AT output cleanup and debug output buffers |
| `daemon/nic.c` | USB mode / functions / NIC type switching and NV persistence |
| `daemon/http.c` | Minimal HTTP responses, binary responses and CORS headers |
| `daemon/loginpage.c` | Login-page/theme config storage (`/etc_rw/z39web_login.conf`), avatar and login-page background save/read (`/etc_rw/z39web_avatar`, `/etc_rw/z39web_bg`) |
| `daemon/optimize.c` | `-o/--optimize <profile>` runtime optimization: sets the stock web duplicate-feature NVs to 0 per profile and records the active profile (`optimize_active()`) |
| `daemon/ttl.c` | TTL read/apply and boot restore (NV `ttl_value`, `/etc_rw/z39web_ttl`, `ip_default_ttl`, iptables mangle rules) |
| `daemon/remote.c` | Remote control config: backend selection (`remote_mode`: szxf / REMO DM, `remo-a/b/c` force a generation); szxf NV keys plus `ps` probe for `/bin/terminal_mgmt`; REMO DM three-generation auto detection (host binary markers: `guanghetong_ftse`→C, `dm switch is off`→B, only `[REMO_dm]`→A), `remo-a/b/c` override, NV reads/writes (`remo_dm_switch`/`remo_dm_main_enable`/`remo_dm_request_host`/`remo_dm_request_path`/`remo_dm_request_port`/`remo_dm_disable`/`zte_wifi_pwd` + `nv save`), MD5 token computation, `/etc_rw/func_nv` mirror (C), 5468 (A) / 5469 (B/C) message queues, host `zte_ufi`/`zte_mifi`/`zte_cpe`/`zte_dm` and external `remo_dm_main` process probes; REMO MQTT feature detection (`/bin/remo_mqtt_dev` and other clients, `libmqtt_client.so`), 7 NV keys with `nv save`, `/etc_rw/z39_mqtt.conf` switch, client restart and boot-time suppression, `/proc` runtime log (process/fds/port connections) |
| `daemon/tm.c` | Remote daemon supervision and output capture: `--tm-supervise` runs `/bin/terminal_mgmt` on a pty and copies its stdout/stderr into `/tmp/terminal_mgmt.log` (64 KB cap); `tm_start`/`tm_stop`/`tm_starting`/`tm_log_tail` |
| `daemon/web.c` | Static web file server on the listening port (default root `/etc_ro/z39_web`, overridable via `-s/--s`) |
| `daemon/routes.c` | Request parsing, routing and endpoint handlers |
| `daemon/main.c` | Listening socket, main loop and `_start` entry |
| `daemon/syscall.S` / `daemon/link.ld` | `syscall6` (ARM AAPCS 7-argument syscall bridge) and linker script (base address `0x10000`) |

### Web frontends and hook (web/)

| Path | Responsibility |
|---|---|
| `web/console/` | Original standalone web console: `index.html`, `css/style.css`, `js/app.js`, `favicon.svg`, `assets/head_cyan.png` (default avatar, third-party fan illustration for decoration only; copyright belongs to its author); includes the remote control page (shown when szxf or REMO DM is available); the About page shows the current version (`version` from `/auth/status`) and the latest version (read from the repository root `version` file) without any upgrade prompt — updating is left to the user; it also links the license document (`LICENSE`) and the issues page |
| `web/hook/` | External hook for the stock ZTE web UI: `js/z39ext/hook.js`, 6 feature modules (including the szxf / REMO DM remote control page `remote_config`), `subpg/z39ext/*.html` standard ZTE page fragments, `tmpl/z39ext/*.html` REMO/UFI page templates and `install_hook.py` (leaves stock files untouched; only injects one script tag into `index.html`) |

### Installer and docs

| Path | Responsibility |
|---|---|
| `installer/src/Z39WebInstaller.cs` | Windows installer (.NET Framework 3.5 WinForms, dark-teal theme UI + live streaming install log + CLI mode + multi-device selection by IMEI + online version update check that refuses installs from outdated versions and points to GitHub Releases) |
| `version` | Project/installer version (extensionless, e.g. `1.0.2`); `installer/build.sh` generates `src/BuildInfo.g.cs` from it and the installer compares it with the remote `version` on startup — when the remote version is newer, installation is refused and the user is directed to GitHub Releases |
| `installer/build.sh` | Reads root `version`, builds the installer and assembles `installer/dist/` (`payload/bin`, `payload/web/{hook,console}`, `adb/`) |
| `installer/README.md` | Installer release layout, CLI and UI notes |
| `docs/zx297520-usb-kernel.md` | ZX297520 USB kernel capability research and NIC type test notes (Chinese) |
| `build.sh` / `Makefile` | Backend build entry (output `build/z39webd`) |

## Build

Requires GNU Arm Embedded Toolchain (tested with `arm-none-eabi-gcc 15.2.1`):

```sh
./build.sh        # or: make; output build/z39webd
```

Output: `build/z39webd` (~56 KB static ELF, no libc dependency, raw syscalls only).

Manual build:

```sh
mkdir -p build
for f in util proc auth baseband band cell debug nic http routes main web loginpage optimize ttl remote tm; do
  arm-none-eabi-gcc -O2 -mthumb -march=armv7-a -mfloat-abi=soft -nostdlib \
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -Idaemon -Wall \
    -c daemon/$f.c -o build/$f.o
done
arm-none-eabi-gcc -O2 -mthumb -march=armv7-a -mfloat-abi=soft -nostdlib \
  -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns \
  -T daemon/link.ld -Wl,--build-id=none -o build/z39webd build/*.o daemon/syscall.S
```

## Command-line options

`z39webd [OPTIONS]`

| Option | Description |
|---|---|
| `-h`, `--help` | Show help, version and project URL, then exit |
| `-V`, `--version` | Show version and project URL, then exit (`-v` also accepted) |
| `-p`, `--port <port>` | TCP listen port, default `39` (`1-65535`) |
| `-s`, `--s <dir>` | Run web files separately: serve static web files from `<dir>` on the listening port (default `/etc_ro/z39_web`, the standalone console directory; when it does not exist non-API requests return `not_found`; alias `--serve`) |
| `-i`, `--ignore-lock` | Ignore the single-instance lock (allow multiple instances; alias `--no-lock`) |
| `-f`, `--lock-file <path>` | Lock file path, default `/tmp/z39webd.lock` |
| `-o`, `--optimize <profile>` | Runtime profile and web NV optimizations: `szxf` (sets the stock web duplicate/conflict NV keys to 0: `band_select_enable`, `cstm_webui_bandselect`, `cstm_webui_imei`, `cstm_webui_ttl`), `remo` (no NV overrides; enables REMO DM remote control with automatic generation detection) and `remo-a` / `remo-b` / `remo-c` (no NV overrides; force the early / middle / late REMO DM generation); `-o szxf` enables szxf remote control and `-o remo*` enables REMO DM remote control, while without the matching profile `/remote/*` returns `not_supported` and the pages hide the entry; applied once at every startup, unknown profiles are rejected as a bad argument |

- Long options accept `--opt value` and `--opt=value`; short options accept `-p 39` and `-p39`.
- Single-instance locking uses `flock(LOCK_EX|LOCK_NB)`: a second instance exits with code `4`, an unusable lock file exits `5`, bad arguments exit `2`.
- `--help` / `--version` include the version, project URL, `zx297520_39_webd By punguin-32k` and the copyright / GNU AGPL-3.0 license notice; every normal daemon startup also prints the same license notice (copyright, no-warranty statement and license URL) at the beginning of the log.

## Deploy and run

Requires root (ADB is available in debug mode; if the USB network is unavailable, reach it via `adb forward`):

```sh
adb push web/console/. /tmp/z39_web/
adb push build/z39webd /tmp/z39webd
adb shell 'chmod +x /tmp/z39webd; cd /tmp; sh -c "trap \"\" HUP; ./z39webd -s /tmp/z39_web >/tmp/z39webd.log 2>&1 < /dev/null &"'
```

- Listens on `0.0.0.0:39`; without `-s` the static root defaults to `/etc_ro/z39_web` (standalone console directory). When that directory does not exist (e.g. `web/hook/`-only installs) non-API requests return `{"result":"failure","error":"not_found"}` instead of falling back to the stock `/etc_ro/web`.
- Open `http://<device-ip>:39/`; login is required first (device admin password, default `admin`, sharing the goahead NV login state). The login page shows the hint “在原有web登陆后直接访问39web可以无需登录 / 此处登陆也会登陆原web”.
- Login-page settings (welcome names, login hint, theme color, full-panel stripes toggle, avatar, login-page background) can be edited with live preview in **登录页管理** after login and persist in `/etc_rw/z39web_login.conf` (`/etc_rw` -> `/mnt/userdata/etc_rw`), `/etc_rw/z39web_avatar` and `/etc_rw/z39web_bg`; the avatar (max side 512) and background (max side 1280) are scaled on a browser canvas and re-encoded as JPEG before upload (targets 180 KB / 300 KB, server limits 200 KB / 320 KB).
- Logs go to stdout (redirected to `/tmp/z39webd.log` above); run `killall z39webd` before restarting; `/tmp` is wiped on reboot.

### REMO / UFI SDK notes (e.g. R1869X, squashfs)

The REMO/UFI stock web uses `js/config/ufi/menu.js` with parent `#device_setting` and loads page templates from `tmpl/*.html` (sidebar hardcoded inside each template as `.nav_right ul`). `hook.js` detects `#device_setting` in the route table and switches to the REMO route set (parent `#device_setting`), appends our entries to the 「高级设置」 sidebar and hides the stock `升级(#ota_update)` / `USSD(#ussd)` / `DDNS(#ddns)` entries, serving our pages from `tmpl/z39ext/*.html` (which also omit those three entries). `z39webd` has a built-in AT bridge (SysV message queues to farps, no `/bin/gsmtty` needed), so AT / band / cell / debug / NIC APIs work; when `AT+MAC?` returns `FFFFFFFFFFFF`, `read_mac` falls back to NV `wifi_mac`/`lan_mac`.

### squashfs rootfs (NV path_sh/path_ro redirection install)

On squashfs devices (e.g. some MZ805 / UZ901 models, `/dev/root on / type squashfs (ro,...)`) the rootfs is read-only and cannot be `mount -o remount,rw /`. The installer automatically switches to NV redirection on squashfs devices (no firmware repacking needed; both the Windows GUI installer and `--auto-install` are supported):

- The device NV provides `path_sh` (default `/sbin`) and `path_ro` (default `/etc_ro`). Running `nv set path_sh=/etc_rw/sbin/` and `nv set path_ro=/etc_rw/etc_ro/` followed by `nv save` makes firmware scripts/components read those directories from the writable `/etc_rw` (`/mnt/userdata/etc_rw`, jffs2 space) instead (not a real mount — just path redirection, persisted across reboots).
- After redirection the device no longer reads the original directory contents, so the installer builds mirrors under `/etc_rw/sbin` and `/etc_rw/etc_ro`: all stock files/directories are symlinked back to their original locations (`/etc_rw/sbin/xxx -> /sbin/xxx`, `/etc_rw/etc_ro/xxx -> /etc_ro/xxx`) and only files that need modification are copied and injected, saving jffs2 space:
  - `/etc_rw/sbin/`: `global.sh` and `rm_dev.sh` are copies of the stock files with the z39webd startup block appended; all other entries are symlinks to `/sbin/*`; the `z39webd` binary lives at `/etc_rw/sbin/z39webd` (`/usr/bin` is read-only on squashfs). The AT bridge is built into `z39webd` itself (`daemon/at.c`, speaking the SysV message-queue protocol to farps), so no `/bin/gsmtty` or `libatutils.so` is required and firmwares such as REMO / R1869X get full AT / band / cell / debug / NIC support.
  - `/etc_rw/etc_ro/`: stock top-level `/etc_ro` entries are symlinked to `/etc_ro/*` (except `web`); `/etc_rw/etc_ro/web/` is a real directory where `index.html` is a copy with the `hook.js` injection and the other entries are symlinks to `/etc_rw/orig_web/*`; `js/`, `subpg/` and `tmpl/` are real directories (stock entries individually symlinked to `/etc_rw/orig_web/{js,subpg,tmpl}/*`, plus the `z39ext/` hook files); for REMO/UFI stock web roots (with `tmpl/`) the installer also pushes `tmpl/z39ext/*.html` page templates; the standalone console is placed at `/etc_rw/etc_ro/z39_web/`.
- Boot hook: the installer appends the startup block to `/etc_rw/sbin/global.sh` (loaded at boot by firmware scripts through `$path_sh`) and `/etc_rw/sbin/rm_dev.sh` (for firmware that runs `$path_sh/rm_dev.sh`), guarded by `/tmp/z39webd.boot.done` so it runs once: first `mount -o bind /etc_ro/default/default_parameter_user` mounts the factory-reset override file, then `mount -o bind /etc_ro/web /etc_rw/orig_web` keeps the original squashfs web files reachable (avoiding symlinks looping back into the overmounted `/etc_ro/web`), then `mount -o bind /etc_rw/etc_ro/web /etc_ro/web` lets the stock goahead (which hardcodes its web root to `/etc_ro/web` and ignores `path_ro`) serve the redirected web tree, and finally starts `/etc_rw/sbin/z39webd -s /etc_rw/etc_ro/z39_web` (with `-o szxf` on szxf SDK devices and `-o remo` on REMO/UFI SDK devices).
- Factory-reset persistence: a factory reset runs `cfg_reset()` in `zte_ufi`, which clears the `cfg` config and reloads defaults from `/etc_ro/default/default_parameter_sys` and `default_parameter_user` (`path_sh=/sbin`, `path_ro=/etc_ro`); `/mnt/userdata` and nvrofs are not wiped. The installer copies `default_parameter_user` to `/etc_rw/z39_bak/default_parameter_user.z39` and appends `# z39web_nv_override`, `path_sh=/etc_rw/sbin/`, `path_ro=/etc_rw/etc_ro/`, then bind-mounts it over `/etc_ro/default/default_parameter_user` at install time and from every boot hook. During a factory reset nvserver re-reads that file, gets the overridden paths, and writes them back to `nv/main/cfg` and its backup, so the redirection and installation recover automatically after reboot (verified across multiple consecutive factory resets). The nvrofs items in `/mnt/nvrofs/nvroall.bin` also survive a factory reset byte-for-byte, but the firmware has no generic nvrofs-to-cfg loader (only a few fixed items are loaded by `nv_init`), so nvrofs is not used for `path_sh`/`path_ro`.
- The installer mounts and starts z39webd immediately after installation and verifies port-39 `/auth/status`, the console home page and the port-80 stock web hook injection. Uninstalling unmounts the `default_parameter_user` and web bind mounts, stops z39webd, restores the original `path_sh`/`path_ro` from `/etc_rw/z39_bak` with `nv save`, removes `/etc_rw/{sbin,etc_ro,orig_web,z39_bak}`, and leaves the squashfs files untouched.

#### Optional: offline unpack and repack (write files into the squashfs image)

To modify the firmware image offline (without NV redirection), unpack the rootfs image on a PC, add `z39webd` and the web files, then repack and flash it back (run as root / with `sudo` to preserve permissions and ownership, back up the original firmware first; paths below are relative to the rootfs root):

1. **Unpack the rootfs image** (taken from the firmware package or dumped from the device rootfs partition):

   ```sh
   unsquashfs -s rootfs.squashfs          # inspect the original compression / block size; reuse them when repacking
   sudo unsquashfs -d squashfs-root rootfs.squashfs
   ```

2. **Add the device-side daemon**:

   ```sh
   sudo install -D -m 755 build/z39webd squashfs-root/usr/bin/z39webd
   ```

3. **Start on boot**: same as on jffs2 devices, the stock `/etc/rc` runs `sh /sbin/rm_dev.sh`; append this block to that script:

   ```sh
   # z39webd: 39-port API helper for the z39ext web hook
   if [ -x /usr/bin/z39webd ]; then
       (sh -c 'trap "" HUP; /usr/bin/z39webd -s /etc_ro/z39_web >/tmp/z39webd.log 2>&1 </dev/null &')
   fi
   ```

   On szxf SDK devices (`nv get zcgmi` returns `SZXF`, e.g. F231) use `/usr/bin/z39webd -s /etc_ro/z39_web -o szxf >/tmp/z39webd.log 2>&1 </dev/null &` instead; on REMO/UFI SDK devices use `/usr/bin/z39webd -s /etc_ro/z39_web -o remo >/tmp/z39webd.log 2>&1 </dev/null &`; keep `squashfs-root/sbin/rm_dev.sh` mode `755`. If the firmware has no `/sbin/rm_dev.sh`, append the same block to `/etc/rc` or the corresponding init script (make sure that script is actually executed at boot).

4. **Add the web files (two styles — use either one or both)**:

   - **Invasive style (stock ZTE web hook `web/hook/`, modifies the stock web directory)**: mount the z39ext extension into the stock `/etc_ro/web`, then use the extension menus from the stock port-80 pages:

     ```sh
     python3 web/hook/install_hook.py squashfs-root/etc_ro/web
     ```

     This copies `web/hook/js/z39ext` to `squashfs-root/etc_ro/web/js/z39ext`, `web/hook/subpg/z39ext` to `squashfs-root/etc_ro/web/subpg/z39ext`, and injects `<script src="js/z39ext/hook.js"></script>` before `</body>` of the stock `index.html` (all other stock files stay untouched; the script is idempotent and skips if already injected; keep files `644` and directories `755`).

   - **39 style (standalone port-39 console `web/console/`, stock web untouched)**: put the standalone console under `/etc_ro/z39_web` and open `http://<device-ip>:39/` (after login); the stock `/etc_ro/web` is left unchanged:

     ```sh
     sudo mkdir -p squashfs-root/etc_ro/z39_web
     sudo cp -a web/console/. squashfs-root/etc_ro/z39_web/
     ```

     This installs `index.html`, `favicon.svg`, `css/style.css`, `js/app.js` and `assets/head_cyan.png` (keep the `web/console/` directory layout; `z39webd` defaults its static root to `/etc_ro/z39_web` and the startup line above already passes `-s /etc_ro/z39_web`).

   - Both styles can be installed together (matching what the installer does by default on jffs2 devices); the 39 style alone leaves the stock web untouched, and the invasive style alone works without `/etc_ro/z39_web` (the port-39 root returns `not_found` while the API endpoints keep working).

5. **Repack and flash back**:

   ```sh
   # adjust compression and block size to match `unsquashfs -s` output (e.g. xz / 128K above)
   sudo mksquashfs squashfs-root rootfs.new.squashfs -comp xz -b 128K -noappend
   ```

   Flash it with the firmware flashing tool or write it to the rootfs partition (make sure the new image fits the partition), then verify after boot:

   ```sh
   adb shell 'ps | grep z39webd; ls -l /usr/bin/z39webd /etc_ro/web/js/z39ext /etc_ro/z39_web; cat /tmp/z39webd.log'
   ```
- On szxf SDK devices (`nv get zcgmi` returns `SZXF`, stock route table contains `#band_selection`, e.g. F231) add `-o szxf` (e.g. `./z39webd -o szxf`): the startup sets the stock web NV `band_select_enable`, `cstm_webui_bandselect`, `cstm_webui_imei` and `cstm_webui_ttl` to 0, disabling the stock band selection / IMEI editor / TTL setting, and enables the szxf remote control feature (`GET /optimize/status` returns `profile:"szxf"` and `remote:"szxf"`, which unlocks the endpoints and UI entries); the log prints `[z39webd] optimize szxf: <key>=0 ok`.
- On REMO devices start with `-o remo` (e.g. `./z39webd -o remo`): no NV value is changed; it only sets the active profile to `remo` and enables REMO DM remote control (`GET /optimize/status` returns `profile:"remo"` and `remote:"remo"`; the log prints `[z39webd] optimize remo: active`). The `-o` profile decides the remote backend (`-o remo` for REMO DM, `-o szxf` for szxf, no profile disables remote control; the installer appends `-o remo` automatically on REMO/UFI SDK devices).
- Remote daemon output capture: `/bin/terminal_mgmt` is a built-in device component; the installer neither installs nor replaces it (the legacy `/sbin/terminal_mgmt` wrapper pushed by older installers is removed on install). `daemon/tm.c` launches `/bin/terminal_mgmt` on a pty and copies its stdout/stderr into `/tmp/terminal_mgmt.log` (64 KB cap, `/tmp` is tmpfs and cleared on reboot): saving the remote config restarts/stops it immediately through the same supervisor (`enabled=1` stops the old process and starts a new one so new settings apply at once, `enabled=0` terminates it); at boot the stock `/etc/rc` starts `/bin/terminal_mgmt` directly when `terminal_mgmt_enable=1`, and about 3 seconds after startup `z39webd` adopts it via `remote_boot_adopt` — stopping the stock-started process and restarting it under the pty supervisor so output capture continues; `/tmp/terminal_mgmt.time` records the start timestamp so the state shows Starting for 3 seconds.
- REMO DM remote control: `z39webd` enables the `remote:"remo"` backend when started with `-o remo` (or `remo-a/b/c` to force a generation; without the profile remote control is disabled; the installer appends `-o remo` on REMO/UFI SDK devices). In the tested early firmware (R1869X `zte_ufi`) the DM entry thread reads `remo_dm_main_enable` and only enters the DM main loop when its `atoi` value is not `1` (`msgget(5468, 0600|IPC_CREAT)`, waiting for network and SNTP year >= 2020 before initialising and reporting); with the default `remo_dm_main_enable=0` the DM thread already runs at boot, while setting it to `1` removes the 5468 queue after reboot; `remo_dm_switch` is not referenced by `zte_ufi`/`goahead`/`libremo*` or any web resource (only present in `default_parameter_user`), so saving writes both keys in sync (enable: `remo_dm_switch=1`, `remo_dm_main_enable=0`; disable: `remo_dm_switch=0`, `remo_dm_main_enable=1`). Middle firmware (reverse-engineered MZ32S `新讯MZ32S_V1.2-Band135_原始Dump`: `zte_mifi` 652176B + `libremo_*` + `/bin/remo_fota_se`; NV main cfg defaults `remo_dm_switch=` empty, `remo_dm_main_enable=0`, `remo_dm_request_host=tuisong.lienni.com`, `remo_dm_request_path=/xinxunpushapiyy/recv.do?`, `remo_dm_request_port=80`, i.e. enabled by default): `sub_DBC0` @0xdbc0 reads `remo_dm_main_enable` (str 0x70650) and calls `sub_6B5DC` only when `atoi != 1`; `sub_6B5DC` @0x6b5dc calls `cfg_get_item("remo_dm_switch")`, prints `[remo_dm] %s dm switch is off` @0x6b5fe and returns when `strcmp(s,"0")==0`, otherwise calls `msgget(5469, 896)` @0x6b60e (queue key 5469); an empty/missing switch counts as non-zero and keeps DM running; `sub_6AC78` @0x6ac78 requires non-empty host/path/port or server address init fails. Late firmware (reverse-engineered `mz32w_v2.1-http`: `zte_mifi` 666340B + `libremo_*` + `/bin/guanghetong_ftse`, `[GUANGHETONG]` DM logs): `sub_DD00` @0xdd00 reads `remo_dm_main_enable` (str 0x72744) and calls `sub_6D6F0` when `atoi != 1`; `sub_6D6F0` @0x6d6f0 calls `cfg_get_item("remo_dm_switch")` (str 0xa3a40) but never uses the result (disassembly at 0x6d6f8 falls straight into `movw r0,#5469; blx msgget` @0x6d704 with no strcmp), so writing `remo_dm_switch=0` cannot stop DM; `sub_6CC10` @0x6cc10 reads host/path/port and `zte_wifi_pwd` (str 0xa33b6), and when any field is empty, `strlen(zte_wifi_pwd)!=32`, or the uppercase hex `MD5("xinxun"+host+"xinxun"+path+"xinxun"+port+"566")` (str 0xa33c3) mismatches `zte_wifi_pwd`, it `snprintf`s the built-in host/path/80 fallback (obfuscated literals at file offset 0x9a0a6 `cccccc-v2.ccica-ccc.xom`, `/miffuck/httfuck/xx?`); `sub_6CDF0` @0x6cdf0 (report_headle) starts by reading `remo_dm_disable` (str 0xa3427) and returns -1 with `... is not ok!` when it is `"1"`, skipping HTTP entirely; `libatext.so` `xinxun_write_dmkey` @0x45fc (AT `XWDMKEY=`, registered by `ext_amt_regist` @0x5294, xrefs 0x52fa/0x5302) validates the same MD5 and only then `cfg_set("zte_wifi_pwd", arg); cfg_save` and replies `XWDMKEY SUCCESS`, otherwise error 8003; the `mz32w_v2.1-http` NV was modified to `remo_dm_request_host=1.2.3.5`, `remo_dm_request_path=/fuckyou`, `remo_dm_request_port=80`, `zte_wifi_pwd=A9B9FCEF72EC93DC25E7E6FB25C4E63F` (actual MD5 is `1E80EC8DF45B5924CFCC2CFC5F382497`), so the check fails and triggers the built-in domain fallback — exactly the resistance against disabling the external server. Late mqtt variant (`MZ32WCA_CN14_XDMPTZ_ZXDF_P42U28_W_177_20260109`: `zte_mifi` 668464B + `libght_*`/`libguanghetong_*` + `/bin/guanghetong_ftse`): `zte_mifi` contains `guanghetong_ftse` and `AT+ZVSIM` (`sub_4E654` @0x4e654 resets `remo_dm_request_host/path` to `xinxun-v2.china-m2m.com` / `mifiapi/httpapi/yy?` or `outv2.china-m2m.com` / `mifiapi/httpapi/other?` then `cfg_save+reboot`), `sub_48790`/`sub_49A48` read/write `remo_dm_switch` and mirror via `sub_49838` to `/etc_rw/func_nv/<key>`, but there is no `remo_dm_main_main` (no built-in DM engine); `/etc/rc:183` starts the external `remo_dm_main` when `remo_dm_main_enable==1` and `/mnt/userdata/bin/remo_dm_main` exists (otherwise resets to 0 and reboots); `remo_board_sn=12025051334043`. `z39webd` scans host binaries in one pass for these markers (`guanghetong_ftse`→C, `dm switch is off`→B, `remo_dm_switch` ref→B/C, only `[REMO_dm]`→A, `/etc/rc` containing `guanghetong_ftse` as fallback), adds a `gen` field to `/remote/status` and supports `-o remo-a/b/c` overrides; `enabled` follows each generation's effective semantics (A: `main_enable!="1"`; B: `main_enable!="1" && switch!="0"`; C built-in engine: `main_enable!="1" && disable!="1"`; C external-engine variant: `disable!="1" && (switch=="1" or main_enable=="1" when switch is missing)`); `state` prefers the external `remo_dm_main` process, otherwise requires enabled + built-in DM engine + the generation queue (5468 for A, 5469 for B/C) + live host process (disabled devices are no longer reported as running). host/path may be empty or up to 127 bytes and the port may be empty or 1-65535; saving only writes NV with `nv save`, effective after a reboot.

## Stock ZTE Web external hook (web/hook/)

`web/hook/` separates our ZTE Web changes (module settings, band lock, cell lock, command debug, NIC config, plus the szxf / REMO DM remote control config) from the stock web: all stock files (`/etc_ro/web` HTML/JS/CSS/i18n) stay untouched; the hook only adds `js/z39ext/`, `subpg/z39ext/` (standard ZTE web) and `tmpl/z39ext/` (REMO/UFI web) (from repository `web/hook/js/z39ext/`, `web/hook/subpg/z39ext/`, `web/hook/tmpl/z39ext/`) and injects one line `<script src="js/z39ext/hook.js"></script>` before `</body>` in `index.html`.

```sh
python web/hook/install_hook.py <stock-web-root>
```

- At runtime `hook.js` appends 5 base routes to the RequireJS route table (standard ZTE web: `ext/menu` / `ext/menu_pppoe`; REMO/UFI web: `config/ufi/menu`) and injects the five base entries (模组设置 / 频段锁定 / 小区锁定 / 命令调试 / 网卡配置) into stock pages whose advanced-settings sidebar contains a `#filter_main` link (standard ZTE) or the `#sleep_mode` + `#others` links (REMO/UFI 「高级设置」 sidebar, parent `#device_setting`); it also probes `GET :39/optimize/status` asynchronously and when it returns `remote:"szxf"` (or the legacy `profile:"szxf"`) or `remote:"remo"` adds a 6th route `#remote_config` and the 「远控配置」 menu entry (kept in order after 「网卡配置」).
- The 6 pages (5 base pages + the remote control page) are served from page templates + `js/z39ext/*.js` (anonymous AMD modules); their API calls go to `:39` on the same host (`z39webd`, sharing the login state with goahead; CORS headers included). Standard ZTE web uses `subpg/z39ext/*.html`; REMO/UFI web loads pages via `router.js` as `text!tmpl/<path>.html` + module `init()`, so it uses `tmpl/z39ext/*.html` (`<div id="innerContainer">` fragments with sidebar `ul[data-z39ext-remo="1"]` completed/highlighted by `hook.js`, `data-trans` texts resolved through the `$.i18n.prop` override, styled like the stock REMO advanced-settings pages).
- Route hashes: `#baseband_setting`, `#band_lock`, `#cell_lock`, `#cmd_debug`, `#nic_config`, `#remote_config` (registered when `profile`/`remote` of `/optimize/status` is `szxf` or `remo`, i.e. `-o szxf` or `-o remo`). Band lock uses the new `#band_lock` hash so the stock `#network_info` page and its links remain fully functional.
- `hook.js` overrides `$.i18n.prop` to supply added/changed translations (Chinese and English, including the 6 pages plus the `copyright` / SIM-selection label overrides) across language switches, and keeps the JSON parse fallback (`errorType:"Unknown"`) used by `com.js`.
- Stock `index.html` gets only the single hook script tag; `js/main.js`, `js/ext/menu*.js`, `js/com.js`, `subpg/*.html` and `i18n/*.properties` are not modified.
- **Multi-SDK support**: szxf SDK devices are identified by `nv get zcgmi` returning `SZXF` (not tied to a single model); `z39webd -o szxf` sets the stock band selection / IMEI / TTL NV switches to 0. `hook.js` hides the stock OTA/FOTA, USSD and DDNS sidebar entries on every SDK (both on z39ext pages and in the stock advanced-settings sidebar, since the extension pages replace them); when the stock route table contains `#band_selection` (szxf/F231 SDK), the hook also hides stock features that duplicate the z39ext pages: `#frmAtCmd` (AT command box, no NV switch), `.setImei` (IMEI setter), `.setTTLForm` (TTL setting), the 「基带调试」 heading and the sidebar links to `#band_selection` (most stock pages do not bind the NV switch). `z39webd` reads the module SN NV-first with AT fallback (REMO reads NV `remo_board_sn`, e.g. the 18-character `JJ0505042960405103`; standard devices fall back to `AT+BOARDNUM?`, e.g. `XF251402003292`), and the SN input length / validation is relaxed to 14-32 alphanumeric characters (`[0-9A-Za-z]{14,32}`).
- **REMO / UFI SDK** (e.g. R1869X, squashfs): the stock web uses `js/config/ufi/menu.js` (routes with parent `#device_setting` and `tmpl/*.html` pages whose `.nav_right` sidebar is hardcoded in each template). `hook.js` switches to a REMO route set (parent `#device_setting`), appends our entries to the 「高级设置」 sidebar and uses `tmpl/z39ext/*.html`; `z39webd` has a built-in AT bridge (SysV message queues to farps, no `/bin/gsmtty` needed) so AT / band / cell / debug / NIC APIs work; the module SN is read NV-first from `remo_board_sn` and MACs NV-first (`wifi_mac` etc.); `read_mac` falls back to NV `wifi_mac`/`lan_mac` when AT returns `FFFFFFFFFFFF`. For writes on REMO, SN goes to nvro item 60 (same as `AT+MSN=`) and is synced to `remo_board_sn`/`remo_sn`; Wi-Fi/LAN MACs write `AT+MAC=`/`AT+MAC2=`, NV `wifi_mac`/`m_wifi_mac` and the two-line `/etc_rw/wifimac` file (adding the missing second line prevents the ssv6x5x driver from falling back to `00:33:33:33:33:33`); IMEI goes to nvro item 0 and is synced to NV `imei`; reboot reloads them via `zte_ufi`/driver. On REMO/UFI web the remote control page appears when started with `-o remo` (the installer appends `-o remo` on REMO/UFI SDK devices): after `hook.js` sees `profile:"remo"`/`remote:"remo"` from `/optimize/status` it adds the 「远控配置」 route/menu; all `tmpl/z39ext/*.html` sidebars now carry the `#remote_config` entry statically (active on the remote page and hidden by `hook.js` when remote control is disabled), avoiding sidebar jumps from dynamic insertion. The page relabels “Server address” to “Server path”, shows a “Runtime log” row under the status (a /proc snapshot: process cmdline/status/wchan/threads and the `/proc/sysvipc/msg` queue line), colors not-running green and running red, and includes the three-generation behavior and external-server risk warning in the note; the standalone console shows the 「远控配置」 tab as well, and both UIs render “DM service available (early/middle/late REMO-X)”, `gen` and the process/queue info from `mode:"remo"`. The main title is "DM connection" on REMO (szxf keeps "Remote control"; the sidebar label stays "Remote control"), and an "MQTT connection" section (client status, run status, enable switch, server, port, username, password, report interval, first/loop report tables, runtime log) is appended when an MQTT client is detected and hidden otherwise.

## Windows installer (installer/)

`installer/` contains `Z39WebInstaller.exe`, a Windows 7+ (.NET Framework 3.5, CLR v2) WinForms tool with the same dark-teal theme as the 39 login page (brand panel on the left, fixed device fields and a single log box on the right); installation runs on a worker thread and streams log lines in real time as each step completes. On every launch the log box prints the copyright and GNU AGPL-3.0 license notice, and an “关于” (About) button at the top-right of the right-hand function bar opens a dialog with the version, full license notice, license and license-document links (the release folder bundles the `LICENSE` file). The version comes from the root `version` file (`build.sh` generates `src/BuildInfo.g.cs`); on startup the installer fetches the remote `version` asynchronously and, if a newer version exists, shows “发现新版本 vX.Y.Z” on the left and logs it, and installs from the outdated build are refused: clicking “安装 Web 扩展” shows an update-required prompt that can open the GitHub Releases page, and CLI `--auto-install` refuses with `RESULT=FAIL` as well (users are always directed to `https://github.com/punguin-32k/zx297520_39_web/releases` even before any Release is published; uninstall/restore remains available). It installs `web/hook/` and `z39webd` through a bundled `adb.exe` (not tracked in git) on devices with a writable jffs2 rootfs:

- **Connect device**: enumerates devices in `device` state via `adb devices` and reads `nv get imei` on each device as the identifier (the adb serial is not trusted as an identity). With a single device it is selected automatically (logged as “仅检测到 1 台设备，自动选择: IMEI · serial”); with multiple devices a radio-button dialog titled “当前已连接x台设备，请选择需要连接的设备” is shown (entries show `IMEI · adb serial`). All later adb calls (shell/push/pull/forward) use `-s <selected serial>`, including the single-device case. Detection reads `cr_version`, `nv get zcgmi` (`SZXF` = szxf SDK), `/proc/mounts` rootfs type, `/etc_ro/web` presence and the `#band_selection` menu entry for SDK detection, then fills the fixed device fields. jffs2, ubifs and squashfs rootfs are all supported (squashfs uses the NV redirection method — see “Deploy and run → squashfs rootfs”); for any other unknown rootfs the rootfs field is shown in red and the Install button is disabled.
- **Install**: after clicking, a confirmation box shows “是否确认安装zte_39_web(vX.Y.Z)?” (version from root `version`; if the update check found a newer version the click is refused with a prompt pointing to GitHub Releases). On confirm the log streams each step live (start, backup, per-file pushes, restart and API verification, read-only remount) instead of appearing all at once at the end: `mount -o remount,rw /` → back up `/etc_ro/web/index.html` and `/sbin/rm_dev.sh` to `/mnt/userdata/z39_bak/` → push `/usr/bin/z39webd` (755), `js/z39ext/*` and `subpg/z39ext/*` → inject the hook tag into `index.html` → remove the legacy `/sbin/terminal_mgmt` wrapper left by older installers (the built-in `/bin/terminal_mgmt` is never installed or replaced) → append the z39webd startup block to `/sbin/rm_dev.sh` (the stock `/etc/rc` runs `sh /sbin/rm_dev.sh`; editing that file instead of `/etc/rc` is safer — a broken hook only skips z39webd startup and never blocks boot) and `chmod 755 /sbin/rm_dev.sh` (adb push resets the exec bit) → push the standalone console `web/console/*` to `/etc_ro/z39_web/` (the “ZX297520 控制台” console, served at `http://<device>:39/`) → start `z39webd -s /etc_ro/z39_web` (with `-o szxf` appended automatically on szxf SDK devices, `zcgmi=SZXF`, and `-o remo` on REMO/UFI SDK devices) → verify port 39 `/auth/status` and the console home page via `adb forward` → restore `mount -o remount,ro /`.
- **Uninstall / restore**: kill z39webd and terminal_mgmt, remove pushed files (including legacy `/sbin/terminal_mgmt`, `/etc_ro/z39_web` and `/tmp/terminal_mgmt.*`) and restore `index.html` and `/sbin/rm_dev.sh` from the backup.
- **CLI mode**: `Z39WebInstaller.exe --help | --auto-detect | --auto-install | --auto-uninstall` (`--help` / `-h` prints usage, version and the license notice; every CLI mode starts `installer.log` with the copyright and GNU AGPL-3.0 license notice and also writes it to the console; `RESULT=OK/FAIL`, exit code 0/1; with multiple devices it still uses the first one, so prefer the GUI selection). `--auto-install` checks the remote `version` synchronously first and refuses to install when a newer version exists (logs the GitHub Releases URL, `RESULT=FAIL`); squashfs devices are installed via NV `path_sh`/`path_ro` redirection automatically; other unknown rootfs types are refused without modifying the device.

Build: run `./build.sh` in the repository root to produce `build/z39webd`, then `cd installer && ./build.sh` (reads root `version` to generate `src/BuildInfo.g.cs`, .NET SDK, `TargetFramework=net35`; copies `adb.exe`, `AdbWinApi.dll` and `AdbWinUsbApi.dll` from `$ADB_SRC` or the platform-tools on PATH into `dist/adb/`; these files are not committed). The release folder `installer/dist/` contains `LICENSE` (copied from the repository root) and `payload/` laid out as `bin/z39webd`, `web/hook/{js,subpg}/z39ext/*` and `web/console/*` (see `installer/README.md`). jffs2 devices with `remount,rw`, UBIFS devices (not yet verified on real hardware) and squashfs devices (installed via NV `path_sh`/`path_ro` redirection, see “Deploy and run → squashfs rootfs”) are supported.

## Authentication

Reuses the login state that the stock goahead server stores in NV; cookies are not checked:

- `loginfo == "ok"` and `user_ip_addr == client IP` and `now - user_login_timemark <= 600` seconds; or
- `data_card == "1"`.

Otherwise returns `{"result":"failure","error":"not_login"}`. You can log in through the stock web endpoint (`/reqproc/proc_post`, `goformId=LOGIN`) or call `POST /auth/login` on port 39 (used by the standalone console), which writes the same NV session fields; sessions expire after 600 s idle. Responses include `Access-Control-Allow-Origin: *`.

## HTTP API

All responses are JSON; failures use `{"result":"failure","error":"<code>"}`.

| Endpoint | Parameters | Description / response |
|---|---|---|
| `GET /auth/status` | — | No login required; `{"result":"success","login":true/false,"version":"1.0.2","project":"...","banner":"zx297520_39_webd By punguin-32k"}` |
| `POST /auth/login` | `password=<admin password>` | Verifies NV `admin_Password` and writes the goahead login state (`loginfo=ok`, `user_ip_addr`, `user_login_timemark`); returns `{"result":"success","login":true,"timeout":600}`; errors `missing_password` / `invalid_password` |
| `POST /auth/logout` | — | Clears the login state and returns `{"result":"success"}` |
| `GET /optimize/status` | — | No login required; returns the active `-o/--optimize` profile and remote backend: `{"result":"success","profile":"szxf","remote":"szxf"}` (`profile` is `"szxf"` / `"remo"` / `""`; `remote` is `"szxf"` for `-o szxf`, `"remo"` for `-o remo` or `""` without a matching profile); both web UIs show the remote control entry when `profile`/`remote` is `szxf` or `remo` |
| `GET /remote/status` | Login required; must be started with `-o szxf` or `-o remo` (including `remo-a/b/c`) | Returns remote control config and run state; `mode` is `szxf` or `remo`, and REMO also returns `gen` (`a`/`b`/`c`) and `mqtt` (whether an MQTT client was detected, true/false). szxf: `{"result":"success","mode":"szxf","available":true,"enabled":false,"server_name":"ww.zidianmao.cn","uri_field":"/wifi/xin_feng_wei_ye/statusUpdate","server_port":"80","state":"stopped","pid":0,"ps":"","log":""}`; `available` reports whether `/bin/terminal_mgmt` exists, `enabled` comes from NV `terminal_mgmt_enable` (`"1"` = true), `server_name`/`uri_field`/`server_port` from NV `TM_SERVER_NAME`/`URI_FIELD`/`TM_SERVER_PORT`; `state` is `stopped` / `starting` (process exists or start timestamp within 3 s) / `running`; `pid` and `ps` come from a `ps` probe of `/bin/terminal_mgmt`; `log` is the last up-to-4KB of `/tmp/terminal_mgmt.log`. REMO: `{"result":"success","mode":"remo","gen":"a","available":true,"enabled":true,"server_name":"1.2.3.4","uri_field":"/Flow/flow_callback?","server_port":"39","state":"running","pid":575,"ps":"  575 admin 0:06 zte_ufi 0 0","log":""}`; `available` means a host binary (`zte_ufi`/`zte_mifi`/`zte_cpe`/`zte_dm`) or the external `remo_dm_main` exists (for the late variant without a built-in DM engine, e.g. MZ32W mqtt, only an existing external `remo_dm_main` counts, so `enabled`/`state` stay false/stopped); `enabled` is the generation-specific effective state; the address fields come from NV `remo_dm_request_host`/`remo_dm_request_path`/`remo_dm_request_port`; `state` is `stopped`/`running` (external `remo_dm_main` process alive, or the host binary has a built-in DM engine and the generation queue 5468/5469 exists in `/proc/sysvipc/msg`; no longer decided by the host process alone, and no `starting`), `pid`/`ps` describe the host process, `log` is the REMO /proc runtime snapshot (first line `[remo] gen=... queue_key=... queue=present|absent pid=...`, followed by `/proc/<pid>/cmdline`, selected `status` fields, `wchan`, `task/*/comm` thread list and the matching `/proc/sysvipc/msg` line; process/queue absence is reported explicitly). `not_supported` when no backend is available |
| `POST /remote/set` | Login required; must be started with `-o szxf` or `-o remo` (including `remo-a/b/c`); `enabled=0/1`, `server_name`, `uri_field`, `server_port` | szxf: writes `terminal_mgmt_enable`, `TM_SERVER_NAME`, `URI_FIELD`, `TM_SERVER_PORT` via `nv set` in order and applies immediately (`enabled=1` stops any existing process and starts a new one through the pty supervisor, `enabled=0` stops it); `server_name` (≤128) / `uri_field` (≤160) must not contain spaces. REMO writes per generation and runs `nv save`, effective after a device reboot: A (early) writes `remo_dm_switch=1/0` and `remo_dm_main_enable=0/1` (0 enable / 1 disable); B (middle) writes `remo_dm_switch=1/0` and `remo_dm_main_enable=0`; C (late) writes `remo_dm_switch=1/0`, `remo_dm_main_enable` (on enable: 1 only when `/etc/rc` has an external launcher and `remo_dm_main` exists, else 0; on disable: 1 when `/etc/rc` has no external launcher so the built-in DM thread is skipped, else 0), `remo_dm_disable=0/1` (0 enable / 1 disable), and when all three address fields are non-empty `zte_wifi_pwd=MD5("xinxun"+host+"xinxun"+path+"xinxun"+port+"566")` in uppercase hex, mirroring switch/host/path/port to `/etc_rw/func_nv/`; all generations write `remo_dm_request_host`, `remo_dm_request_path`, `remo_dm_request_port`; `server_name`/`uri_field` may be empty or limited to 127 bytes without spaces, and `server_port` may be empty (written as empty) or 1-65535. For szxf all three are required (`server_name` ≤128 / `uri_field` ≤160 / `server_port` 1-65535); returns `{"result":"success"}`; errors `invalid_enabled`/`invalid_server_name`/`invalid_uri`/`invalid_port`/`write_failed`/`not_supported` |
| `GET /remote/mqtt/status` | Login required; must be started with `-o remo` (including `remo-a/b/c`) | Returns REMO MQTT config and run state; when no MQTT client is detected returns `{"result":"success","available":false}`. When detected returns `{"result":"success","available":true,"enabled":true,"client":"/bin/remo_mqtt_dev","state":"running","pid":806,"ps":"...","host":"8.155.50.137","port":"1883","username":"xinxun","password":"123456","report_time":"300","table_first":"1,2,...,45","table_loop":"1,2,...,45","log":"..."}`: `enabled` from `/etc_rw/z39_mqtt.conf` (default true), `client` is the detected client path, `state`/`pid`/`ps` come from probing the MQTT client via `ps`, config fields from NV `remo_mqtt_request_host`/`port`/`username`/`password`, `remo_mqtt_report_time` and `remo_mqtt_table_first`/`loop`, and `log` is the /proc runtime snapshot (first line `[mqtt] client=... enabled=... pid=... port=...`, then process cmdline/status/wchan/threads/fds, TCP/TCP6 rows matching the configured port and `/dev/logcat_printf` device) |
| `POST /remote/mqtt/set` | Login required; must be started with `-o remo` (including `remo-a/b/c`) and an MQTT client must be detected; `enabled=0/1`, `server_name`, `server_port`, `username`, `password`, `report_time`, `table_first`, `table_loop` | Writes NV `remo_mqtt_request_host`/`port`/`username`/`password`, `remo_mqtt_report_time`, `remo_mqtt_table_first`/`loop` and runs `nv save`, plus `/etc_rw/z39_mqtt.conf` (`enabled=1/0`); then stops and (when enabled) restarts the MQTT client so the change applies immediately; disabling only stops the client and prevents it from running after boot. Validation: `server_name` 1-63 bytes, `server_port` 1-65535, `username` 1-63 bytes, `password` 1-255 bytes (visible ASCII without whitespace), `report_time` 10-29999999, `table_first`/`table_loop` comma-separated numbers 1-45 of at most 127 bytes. Never writes `remo_mqtt_enable`/`remo_mqtt_dev_enable` (avoids `/etc/rc` resetting the key and rebooting when `/mnt/userdata/bin` lacks the file). Success `{"result":"success"}`; errors `invalid_enabled`/`invalid_server_name`/`invalid_port`/`invalid_username`/`invalid_password`/`invalid_report_time`/`invalid_table`/`write_failed`/`not_supported` |
| `GET /ttl/status` | Login required | Current TTL `{"result":"success","ttl":64}` (from `/etc_rw/z39web_ttl`, then NV `ttl_value`, then `/proc/sys/net/ipv4/ip_default_ttl`) |
| `POST /ttl/set` | Login required; `ttl=<1-255>` | Writes NV `ttl_value`, persists to `/etc_rw/z39web_ttl`, applies `ip_default_ttl` and the `iptables mangle` TTL rules (br0→ttl, wan1/eth0/wlan0-vxd→ttl+1) immediately; returns `ttl`; errors `invalid_ttl` / `write_failed` |
| `GET /baseband/status` | — | `{"result":"success","sn":"...","imei":"...","wifi_mac":"...","lan_mac":"..."}` |
| `POST /baseband/set_sn` | `sn=<14-32 letters/digits>` | Standard devices write `AT+BOARDNUM` + `nv set sn=...`; REMO writes nvro item 60 (≤20 bytes) + NV `remo_board_sn`/`remo_sn`; errors `invalid_sn` / `write_failed` |
| `POST /baseband/set_imei` | `imei=<15 digits>` | Writes `/dev/cpnv` (0x13/0/8/BCD, nvro item 0) and flushes, syncs NV `imei` on REMO; reboot required; `invalid_imei` |
| `POST /baseband/set_wifi_mac` | `wifi_mac=<12 hex, colon/dash allowed>` | `AT+MAC=...`; REMO also syncs NV `wifi_mac` and line 1 of `/etc_rw/wifimac`; `invalid_wifi_mac` |
| `POST /baseband/set_lan_mac` | `lan_mac=<12 hex, colon/dash allowed>` | `AT+MAC2=...`; REMO also syncs NV `m_wifi_mac` and line 2 of `/etc_rw/wifimac`; `invalid_lan_mac` |
| `GET /band/status` | — | `{"result":"success","support":"B1,...","locked":"B1,...","reside":"3,3"}` |
| `POST /band/set_lock` | `band_list=B1,B3,...` | `AT+ZLTEBAND=<9-int bitmask>` + readback + CFUN reset; `invalid_band_list` / `write_failed` |
| `GET /cell/status` | — | `band`, `arfcn`, `pci`, `ci`, `cell_lock_set`, `cell_lock_state`, `network_type`, `cpin` |
| `POST /cell/set_lock` | `lc=0/1&arfcn=<1-6 digits>&pci=<0-3 digits optional>` | Unlock `lc=0` or lock `AT+ZLTELC=1,arfcn[,pci]`, readback and reset; `invalid_cell_lock` / `write_failed` |
| `GET /cell/neighbors` | `force=1` optional | Cached result `{"result":"success","cells":[...]}`; idle `cells:[],scanning:false`; scanning `cells:[],scanning:true,elapsed:N,avg:N`; `force=1` clears cache and starts a background scan |
| `POST /debug/at` | `cmd=<AT command, ≤60 chars>` | Sends `<cmd>\r\n` through the built-in AT bridge (SysV message queue → farps) and returns the raw AT response as `output` / `timeout` / `truncated`; `invalid_at_cmd` / `cmd_too_long` |
| `POST /debug/shell` | `cmd=<≤1024 chars>` | Runs `/bin/sh -c <cmd>`, max 15 s, 8192-byte output cap; `invalid_cmd` / `cmd_too_long` |
| `GET /nic/adb`, `GET /nic/mode` | — | `mode` (0 user/1 debug/2 factory/3 amt), `mode_name`, `adb`, `adbd`, `custom`, `usb_enum_mode`, `functions`, `net_type` (rndis/ecm/mbim), `net_nv` (raw NV `select_type`), `serial_num`, `acm_num` |
| `POST /nic/set_mode` | `mode=0..3` | Compatibility endpoint; runtime switch only (NIC type from NV `select_type`), does not write NV; `invalid_mode` |
| `POST /nic/set_adb` | `enable=1/0` | Compatibility endpoint, equivalent to `mode=1/0` |
| `POST /nic/apply` | `mode=0..3&net=rndis/ecm/mbim&adb=0/1&rndis=0/1&diag=0/1&serial=0/1&acm=0/1` | Applies mode + NIC type + functions, writes NV `select_type` and re-enumerates. `net` optional (current type or rndis); when network is checked, `net` is the first `functions` entry (e.g. `mbim,diag,adb,serial`); at least one function is required. Returns `changed/mode/mode_name/net/net_nv/functions`; errors `invalid_mode` / `invalid_net` / `invalid_funcs` |
| `GET /loginpage/config` | — | No login required; returns `user`, `mate`, `hint1`, `hint2`, `theme` (`#RRGGBB`), `stripes` (full-panel stripes toggle), `has_avatar` and `has_bg` |
| `POST /loginpage/set` | Login required; `user`, `mate`, `hint1`, `hint2`, `theme=#RRGGBB`, `stripes=0/1` | Saves login-page/theme config to `/etc_rw/z39web_login.conf`; errors `invalid_user` / `invalid_mate` / `invalid_hint` / `invalid_theme` / `invalid_stripes` / `write_failed` |
| `POST /loginpage/reset` | Login required | Restores defaults (管理员/初音, default hint, `#39C5BB`, stripes on) and deletes the custom avatar and login-page background |
| `POST /loginpage/avatar` | Login required; raw PNG/JPG body (≤ 200 KB) | Validates magic bytes and saves to `/etc_rw/z39web_avatar`; errors `avatar_too_large` / `invalid_image` / `upload_failed` |
| `POST /loginpage/avatar/delete` | Login required | Deletes the custom avatar (login page falls back to the bundled default) |
| `GET /loginpage/avatar` | — | No login required; returns the uploaded avatar (`image/png` or `image/jpeg`, `Cache-Control: no-store`); `not_found` when none is uploaded |
| `POST /loginpage/bg` | Login required; raw PNG/JPG body (≤ 320 KB) | Validates magic bytes and saves to `/etc_rw/z39web_bg` (replaces the default gradient on the left login panel, stripes and dark scrim stay layered on top); errors `bg_too_large` / `invalid_image` / `upload_failed` |
| `POST /loginpage/bg/delete` | Login required | Deletes the custom login-page background (falls back to the default gradient) |
| `GET /loginpage/bg` | — | No login required; returns the uploaded login-page background (`image/png` or `image/jpeg`, `Cache-Control: no-store`); `not_found` when none is uploaded |

Static files: `GET`/`HEAD` requests that do not match an API route are served from the static root (default `/etc_ro/z39_web`, overridden by `-s/--s <dir>`); `/` maps to `index.html`, missing files/directories return `not_found`, and paths containing `..` or backslashes are rejected.

### Behaviour notes

- **Timeout protection**: AT requests default to 5 s (`/debug/at` 10 s; on timeout the message queue is reclaimed and `timeout:true` is returned); captured external commands (`/bin/nv`, `/bin/sh`, etc.) default to 5 s (`/debug/shell` 15 s), and on timeout the process group is killed and `[z39webd] timeout:` is logged.
- **Band/cell lock**: write, read back to verify, then `AT+CFUN=0` → 1 s → `AT+CFUN=1`; wait for `+CFUN: 1` and restore `AT+ZEMSCI=1`.
- **Neighbor scan**: `AT+ZSCISCAN=?` is triggered once, then `AT+ZNCELLINFO?` is polled every 2 s for up to 60 s; the result is atomically written to `/tmp/zte39_nb.json` and the smoothed duration to `/tmp/zte39_nb.hist`. High-rate polling/retriggering previously rebooted the device, so it stays low-rate.
- **NIC modes**: 0=user (`usb_enum_mode=1`, default PID 1557), 1=debug (0, 0581), 2=factory (2, 0534), 3=amt (3, 0201). Writes `functions` as `<net>[,diag][,adb][,serial][,acm]`, `f_serial/instances_serial=2`, `f_acm/instances=1`, `idVendor=19d2`. With `mbim`: `idProduct=ff00`, `bmAttributes=224`; otherwise `bmAttributes=192`. Ensures `adbd` when `adb` is present, else `killall adbd`.
- **NIC type and NV**: RNDIS → `select_type=select_rndis`, MBIM → `select_type=select_mbim` (persists across reboot). ECM has no NV value (stock firmware only enumerates ECM on host `sysId!=0` or with factory ro NV `forcenetcard_type=force_ecm`), so ECM is runtime-only and NV is written back to `select_rndis` (reboots as RNDIS). NDIS is not offered (no `f_ndis` in kernel).
- **MBIM**: the current firmware's `f_mbim` control channel is unusable on Windows (device reports Code 43 after ~72 s; see `docs/zx297520-usb-kernel.md` section 10.5); kept as an experimental option only.

## References and external projects

This repository contains no third-party source code or binaries. Behaviour was implemented from local reverse engineering of stock firmware on owned hardware, solely for interoperability:

- Stock `goahead` web server: NV login fields and `loginfo` / `data_card` checks;
- Stock `zte_ufi`: USB mode enumeration, `functions`/PID/`bmAttributes` and NV `select_type` / `forcenetcard_type` rules;
- Stock `at_server` / `libatext`: `AT+ZLTEBAND`, `AT+ZLTELC`, `AT+ZEMSCIQ`, `AT+ZSCISCAN`, `AT+ZNCELLINFO`, `AT+BOARDNUM`, `AT+MAC`/`AT+MAC2` commands and response formats.

Those vendor components and firmware images are not distributed here; names and trademarks belong to their owners.
The build uses the open-source GNU Arm Embedded Toolchain (<https://developer.arm.com/downloads/-/gnu-rm>).
If code from other open-source projects is added later, it will be credited here with a link to its repository.

## Disclaimer and license

- Unofficial tool for study, research and debugging of devices you own. Changing SN/IMEI/MAC, locking bands/cells or switching USB modes can make the device unreachable; keep recovery paths (device Wi-Fi / reboot / ADB) in mind.
- Licensed under the GNU Affero General Public License v3.0 (AGPL-3.0-or-later), Copyright (C) punguin-32k 2010~2028, see [LICENSE](LICENSE); contact: punguin2023@163.com.
- Every source file starts with the copyright and AGPL-3.0 license notice; the compiled `z39webd` prints it at every startup and in `--help` / `--version`, the Windows installer prints it in the log box on every start and links the full license in its About dialog, and the port-39 console About page provides the license document link.
