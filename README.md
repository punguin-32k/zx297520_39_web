# z39webd — ZX297520 39 端口后端与 Web 扩展

**简体中文** | [English](README.en.md)

`z39webd` 是运行在 ZTE ZXIC ZX297520 系列（Linux 3.4 ARM；已在 MZ805、F231 等机型上测试通过）上的无依赖静态 ELF 后端，监听 TCP `0.0.0.0:39`，提供 JSON-over-HTTP 接口，用于补充原厂 Web 未开放/受限的模组能力：基带信息读写、TTL 设置、频段锁定、小区锁定与邻区扫描、AT/Shell 命令调试、USB 网卡配置、远控配置（szxf / REMO DM / REMO MQTT / 二次认证 / QRZL 云控 / ALK 云控）、升级控制（REMO FOTA）以及独立 Web 控制台的登录页配置。

本仓库同时包含：

- **`daemon/`** — `z39webd` 后端守护进程源码（C，freestanding，无 libc 依赖）
- **`web/console/`** — 原创独立 Web 控制台「ZX297520 控制台」（原生 HTML/CSS/JS）
- **`web/hook/`** — 原版 ZTE Web 外挂包（模块设置 / 频段锁定 / 小区锁定 / 命令调试 / 网卡配置 / 升级控制（REMO FOTA） / 远控配置（DM连接配置 + MQTT连接配置 + 二次认证配置 / QRZL云控配置 / ALK云控配置））
- **`installer/`** — 面向 Windows 7+（.NET Framework 3.5）的图形/命令行安装器
- **`docs/`** — 技术文档

> 改造版原厂 Web 前端（`/etc_ro/web` 下的 HTML/JS/多语言资源，基于中兴原厂固件修改）涉及 ZTE 版权，未包含在本仓库中，目前单独维护。

## 目录结构

```text
.
├─ daemon/                    # z39webd 后端源码（C）
├─ web/
│  ├─ console/                # 独立 Web 控制台「ZX297520 控制台」
│  └─ hook/                   # 原版 ZTE Web 外挂包（js/z39ext、subpg/z39ext、tmpl/z39ext、install_hook.py）
├─ installer/                 # Windows 安装器工程
│  ├─ src/Z39WebInstaller.cs  # WinForms 界面与 CLI
│  ├─ src/BuildInfo.g.cs      # 由 build.sh 根据根目录 version 生成
│  ├─ build.sh                # 读取 version、编译并组装 dist/（payload、adb 等）
│  └─ README.md               # 安装器详细说明
├─ docs/                      # 技术文档
├─ build.sh / Makefile        # 后端构建脚本，产物 build/z39webd
├─ version                    # 项目/安装器版本（无扩展名，如 1.0.2）
├─ README.md / README.en.md
└─ LICENSE                    # GNU Affero General Public License v3.0 许可证全文
```

## 功能

- **基带设置**：读取/写入 SN、IMEI、Wi-Fi MAC、LAN MAC（写 IMEI 走 `/dev/cpnv` + nvrofs 重挂载）；SN / Wi-Fi MAC / LAN MAC 采用「NV 优先，AT 回退」策略：SN 依次读取 NV `remo_board_sn`/`remo_sn`/`sn` 再回退 `AT+BOARDNUM?`，Wi-Fi MAC 读取 NV `remo_wifi_mac`/`wifi_mac`/`m_wifi_mac` 再回退 `AT+MAC?`/`AT+RWIFIMAC?`，LAN MAC 读取 NV `remo_lan_mac`/`lan_mac` 等再回退 `AT+MAC2?`（无独立 LAN MAC 时回退 `wifi_mac`，如 REMO 的 br0）。写入策略：REMO 的 SN 写 nvro item 60（等价 `AT+MSN=`，`zte_ufi` 启动时由它重载 `remo_board_sn`）并同步 NV `remo_board_sn`/`remo_sn`；IMEI 写 nvro item 0 并同步 NV `imei`；MAC 写 `AT+MAC=`/`AT+MAC2=`（nvro item 124/704）+ NV `wifi_mac`/`m_wifi_mac`（冒号格式）+ `/etc_rw/wifimac` 两行文件（第一行 Wi-Fi MAC、第二行第二 MAC；仅一行时 ssv6x5x 驱动会回退为 `00:33:33:33:33:33`）；重启后生效
- **TTL 设置**：读取/设置出站 TTL（1-255，常用 32/64/65/128）；写入 NV `ttl_value` 并持久化到 `/etc_rw/z39web_ttl`，立即设置 `ip_default_ttl` 与 `iptables mangle` TTL 规则（br0→ttl，wan1/eth0/wlan0-vxd→ttl+1），z39webd 启动时重新应用
- **远控配置（szxf / REMO DM / REMO MQTT / 二次认证 / QRZL 云控 / ALK 云控）**：页面主标题在 REMO 后端下为“DM连接配置”、QRZL 后端下为“QRZL云控配置”、ALK 后端下为“ALK云控配置”（szxf 仍为“远控配置”，侧边栏名称不变），检测到 REMO MQTT 客户端时在同一页面追加“MQTT连接配置”小节；检测到二次认证客户端（`/bin/xinxun_auth` 等）时追加“二次认证配置”小节。`z39webd` 按 `-o` profile 选择远控后端（`-o szxf` 为 szxf，`-o remo` 为 REMO DM 并自动识别固件代际，`-o remo-a` / `remo-b` / `remo-c` 可分别强制早期/中期/晚期代际，`-o qrzl` 为 QRZL 云控，`-o alk` 为 ALK 云控（`iccid_check`）；未带对应 profile 时接口返回 `not_supported`、页面不显示入口）；`GET /optimize/status` 的 `profile`/`remote` 字段返回 `"szxf"` / `"remo"` / `"qrzl"` / `"alk"` / `""`（强制代际时 `profile` 为 `remo-a|b|c`，`remote` 仍为 `"remo"`），两套 Web 页面据此动态开放入口：
  - **szxf（`-o szxf`）**：仅在 `z39webd` 带 `-o szxf` 启动时提供；读取/设置 NV `terminal_mgmt_enable`（是否启用远程控制程序）、`TM_SERVER_NAME`（服务器域名）、`URI_FIELD`（服务器地址）、`TM_SERVER_PORT`（服务器端口）；保存后立即按“是否启用”启动/停止 `/bin/terminal_mgmt`（无需重启，重启后仍按 NV 自动启动）；页面顶部“程序状态”检查 `/bin/terminal_mgmt` 是否存在（存在显示“远控程序可用，当前远控受到支持”，不存在显示“远控文件不存在”）；运行状态分未运行 / 启动中（启动后 3 秒宽限期）/ 运行中|PID xxxx，运行状态区域内同时展示 `ps` 结果；通过 pty 捕获 `/bin/terminal_mgmt` 的 stdout/stderr 输出（最近 64KB，日志文件 `/tmp/terminal_mgmt.log`，接口返回末尾 4KB）并在页面“运行输出”中展示。
  - **REMO DM（`-o remo` / `remo-a|b|c`）**：仅在 `z39webd` 带 `-o remo`（或 `remo-a/b/c`）启动时提供（安装器自动附加 `-o remo`）；读取/设置 NV `remo_dm_switch`（是否启用 DM，1 启用 / 0 禁用）、`remo_dm_request_host`（DM 服务器域名）、`remo_dm_request_path`（DM 服务器路径）、`remo_dm_request_port`（DM 服务器端口，三项均可留空）；宿主服务按 `/sbin|/bin` 下的 `zte_ufi` / `zte_mifi` / `zte_cpe` / `zte_dm` 依次探测，并兼容外部 DM 程序 `/mnt/userdata/bin/remo_dm_main`。固件分三代，按宿主二进制特征自动识别（`/remote/status` 返回 `"gen":"a|b|c"`），保存与状态按实际固件自动适配：早期（REMO-A，`zte_ufi` / `[REMO_dm]` 日志且不引用 `remo_dm_switch`）：开机读取 `remo_dm_main_enable` 且仅当其值不为 `1` 时启动 DM（默认 0 即已启动），保存时同步写入 `remo_dm_switch=1/0` 与 `remo_dm_main_enable=0/1`（启用写 0、禁用写 1），运行状态通过 `/proc/sysvipc/msg` 的 5468 队列与宿主进程探测；中期（REMO-B，`zte_mifi` + `libremo_*` + `/bin/remo_fota_se`，含 `dm switch is off`）：入口仍受 `remo_dm_main_enable != "1"` 控制，DM 主循环额外在 `remo_dm_switch == "0"`（`[remo_dm] ... dm switch is off`）时停止，空/缺失的 switch 视为启用，保存时写 `remo_dm_switch=1/0`、`remo_dm_main_enable=0` 与 host/path/port，队列键 5469；晚期（REMO-C，`zte_mifi` + `/bin/guanghetong_ftse` / `[GUANGHETONG]` DM 日志）：入口仍受 `remo_dm_main_enable != "1"` 控制，但主循环读取 `remo_dm_switch` 后不检查（写 0 无法停止 DM），上报函数仅在 `remo_dm_disable == "1"` 时直接返回阻断上报，服务器地址初始化要求 host/path/port 均非空且 `zte_wifi_pwd == MD5("xinxun"+host+"xinxun"+path+"xinxun"+port+"566")`（32 位大写十六进制），否则静默回退内置服务器（host/path/port 80，即“关闭外连服务器”行为抵抗）；因此保存时写 `remo_dm_switch=1/0`、`remo_dm_main_enable`（启用时仅在有外部 `remo_dm_main` 启动项且程序存在才写 1，否则 0；禁用时若 `/etc/rc` 无外部启动项则写 1 直接跳过内置 DM 线程，否则写 0 并靠 `remo_dm_disable=1` 阻断）、`remo_dm_disable=0/1`（启用 0、禁用 1）、host/path/port，三项均非空时同步写入计算得到的 `zte_wifi_pwd`，并把 switch/host/path/port 镜像到 `/etc_rw/func_nv/`；DM 队列键 5469，无内置 DM 引擎的晚期变体（如 MZ32W mqtt）仅探测外部 `remo_dm_main` 进程。三代均在重启设备后生效；运行状态下方的“运行日志”为 /proc 快照（`/proc/<pid>/cmdline`、`status` 关键字段、`wchan`、`task/*/comm` 线程列表与 `/proc/sysvipc/msg` 对应队列行）；运行状态严格按 `/proc/sysvipc/msg` 对应队列（A 5468，B/C 5469；外部 DM 另按 `remo_dm_main` 进程）判定，不再仅凭 `zte_ufi`/`zte_mifi` 进程存活判断；未运行显示绿色、运行中显示红色。“程序状态”按宿主/外部 DM 程序是否存在显示“DM 服务可用（早期/中期/晚期 REMO-X）”或“未找到 DM 服务程序，当前固件不支持 DM”。注意：启用后设备连接外部服务器存在安全与隐私风险——服务方可能下发自定义限速指令、远程 shell，甚至获取位置信息（把随身 WiFi 变成定位器），请仅连接可信服务器并谨慎启用。
  - **REMO MQTT（特征命中时在同一页面追加“MQTT连接配置”）**：检测 `/bin|/mnt/userdata/bin|/sbin|/usr/bin` 下的 `remo_mqtt_dev` / `remo_mqtt` / `xinxun_mqtt_gxyd` / `xinxun_mqtt_dev_JD` / `xinxun_mqtt_dev_onenet` / `xinxun_mqtt_dev_zk` / `xinxun_mqtt_dev_zk021` / `ght_mqtt_dev_xxzl` / `ctiot_mqtt_client` 或 `/lib|/usr/lib/libmqtt_client.so`（任一存在即命中；MZ32W mqtt 固件含 `/bin/remo_mqtt_dev` 26300B 与 `/lib/libmqtt_client.so`），未命中时页面不显示该小节、`/remote/mqtt/status` 返回 `available:false`，`GET /remote/status` 增加 `"mqtt":true|false`。读取/设置 NV `remo_mqtt_request_host`（1-63 字节）、`remo_mqtt_request_port`（1-65535，默认 1883）、`remo_mqtt_request_username`（1-63 字节）、`remo_mqtt_request_password`（1-255 字节）、`remo_mqtt_report_time`（10-29999999，默认 300）、`remo_mqtt_table_first` / `remo_mqtt_table_loop`（1-45 的逗号分隔数字，长度 ≤127，客户端读取缓冲为 128 字节）。`remo_mqtt_dev` 仅在启动时读取 NV（空 host/port/user/pass 分别回退内置 `n68cd131.cn-shenzhen.emqx.cloud` / `11735` / `remo` / `123456`），连接 MQTT 服务器收发 `$dev/<imei>/report|get|set|get_reply|set_reply`，保存后由 z39webd 结束并重新拉起客户端（立即生效，同时 `nv save` 持久化）。该系列固件的 `/etc/rc` 在 `remo_mqtt_dev_enable != "1"` 时无条件启动 `/bin/remo_mqtt_dev`，而写成 `1` 时会检查 `/mnt/userdata/bin/remo_mqtt_dev`，该文件缺失会执行 `nv set remo_mqtt_dev_enable=0; nv save; reboot`（`remo_mqtt_enable=1` 同样检查 `/mnt/userdata/bin/remo_mqtt` 并复位重启），因此不写这两个键作为开关；是否启用由 `/etc_rw/z39_mqtt.conf`（`enabled=1/0`，缺省 1 即原厂默认运行）控制，禁用时立即结束客户端进程，并在开机后由 z39webd 延时结束原厂启动的客户端。运行状态下方的“运行日志”为 /proc 快照（`/proc/<pid>/cmdline`、`status` 关键字段、`wchan`（设备未导出时为空）、`task/*/comm`、`/proc/<pid>/fd` 最多 40 行含 `/dev/logcat_printf` 与 socket，以及 `/proc/net/tcp`、`/proc/net/tcp6` 中匹配配置端口的连接行和 `/dev/logcat_printf` 设备信息）。注意：MQTT 通道可被服务端下发限速、短信、VPN、白名单、重启/关机、恢复出厂等远程指令，存在安全与隐私风险，请仅连接可信服务器并谨慎启用。
  - **REMO 二次认证（特征命中时在同一页面追加“二次认证配置”）**：检测 `/bin|/mnt/userdata/bin|/sbin|/usr/bin` 下的 `xinxun_auth` / `xinxun_auth_zk`（MZ32W mqtt 固件含 `/bin/xinxun_auth` 230776B），未命中时页面不显示该小节、`/remote/auth/status` 返回 `available:false`，`GET /remote/status` 增加 `"auth":true|false`。读取/设置 NV `xinxun_auth_switch`（启用 1 / 禁用 0；客户端仅在启动时读取，仅精确等于 `"0"` 时退出，空/缺失视为启用）、`auth_custom_host`（认证服务器，≤127 字节，不能含 `/`）、`auth_custom_path`（服务器路径，≤127 字节且以 `/` 开头）、`auth_whitelist<remo_uicc_sim>`（当前卡槽白名单，MZ32W 为 `auth_whitelist2`，分号分隔的 17 位 MAC 地址如 `AA-BB-CC-DD-EE-FF`，总长 ≤799 字节）。`xinxun_auth` 启动后等待网络与 SNTP，按 PLMN 选择运营商流程并访问认证服务器（默认 `http://ww.zidianmao.cn/index/index/getTokenIccid?`）获取 token；取得 token 后设置 `auth_local_switch=1`，并每 30 秒检查在线终端，对不在白名单中的 MAC 插入 `iptables -I FORWARD -m mac --mac-source <mac> -j DROP` 与 `ip6tables -t mangle -I PREROUTING -m mac --mac-source <mac> -j DROP` 规则拦截上网；`auth_onlinelist`、`secondary_auth_list`、`auth_entry_flag`/`auth_entry_result` 等由原厂 goahead 二次认证页面与短信验证码流程维护。保存时写上述 NV 并 `nv save`，同时写 `auth_local_switch=0`，先结束 `xinxun_auth` 进程、删除其插入的 MAC DROP 规则（仅匹配 `mac-source` 且目标为 `DROP` 的 FORWARD / mangle PREROUTING 规则），启用时再重新拉起客户端；不写 `xinxun_auth_enable`/`xinxun_auth_zk_enable`（写成 1 时 `/etc/rc` 会检查 `/mnt/userdata/bin/xinxun_auth`，缺失会复位该键并重启设备；默认分支仍会启动客户端，但客户端读到 `xinxun_auth_switch=0` 会自行退出）。运行状态下方的“运行日志”为 /proc 快照（进程 cmdline/status/wchan/线程/fd、认证相关 NV 状态 `auth_local_switch`/`auth_onlinelist`/`secondary_auth_list`/`auth_entry_flag`/`auth_entry_result`/`send_code_flag`/`send_code_result`/当前白名单键，以及当前 MAC DROP 规则），页面同时显示“认证拦截状态”（`auth_local_switch=="1"` 为已开启）。注意：认证服务器走 HTTP 明文，设备可能连接外部服务器并拦截终端网络，存在安全与隐私风险，请谨慎配置。
- **升级控制（REMO FOTA，`-o remo` 且检测到 FOTA 服务时显示）**：独立页面，位于「远控配置」前方（侧边栏与控制台标签顺序均为 … 网卡配置 → 升级控制 → 远控配置）。仅在 `z39webd` 带 `-o remo`（含 `remo-a/b/c`）且检测到 REMO FOTA 服务程序时显示；`GET /optimize/status` 增加 `"fota":true|false`。探测 `/bin`、`/mnt/userdata/bin`、`/sbin`、`/usr/bin` 下的 `guanghetong_ftse`（晚期固件，`/etc/rc` 中由 `remo_fota_se` 改名而来但 `remo_fota_se_enable` 键名沿用）、`remo_fota_se`（中期固件）以及 `ght_ftse` / `guanghetong_fota_se` / `ght_fota_se` 等变体；未命中时页面与菜单入口不显示、`/fota/status` 返回 `available:false`。页面显示程序状态（路径）、运行状态（`ps` 探测，运行中红色 / 未运行绿色，PID 与 `ps` 行）、当前版本（`cr_inner_version`）、状态消息、运行日志（仅运行中显示：`/proc/<pid>` 的 cmdline/status/wchan/线程/fd，FOTA 相关 NV 快照，以及 `/proc/sysvipc/msg` 的 5463 队列行）与 NV 设置：升级服务器 `fota_request_host`（1-127 字节可见 ASCII，不含空白与 `/`）、升级服务器端口 `fota_request_port`（1-65535）、自动检测新版本 `fota_updateMode`（1 启用 / 0 关闭）、自动检测周期 `fota_updateIntervalDay`（1-365 天）、允许漫游时升级 `fota_allowRoamingUpdate`（0/1）；NV host/port 为空时程序自身回退内置 `www.serverfortest.top:54717`，页面保存要求非空有效值。保存仅写上述 NV 并 `nv save`，不结束/重启 FOTA 进程：MZ32W 的 `zte_mifi` 每 60 秒用 `ps -ef | grep guanghetong_ftse` 检查服务（`sub_4FF48` @0x4ff48 → `sub_4FED4` @0x4fed4，`sub_4FF20` @0x4ff20 在服务缺失且计数 ≥0x1F 时执行 `reboot`），杀进程会导致设备约 1 分钟内重启；原厂 R1869X OTA 页修改服务器后同样提示重启设备。因此修改升级服务器或端口后需重启设备生效（与 FOTA 程序仅在启动时读取 host/port 一致）。不写 `remo_fota_se_enable` / `fota_dm_enable` / `remo_fota_watchdog_enable`（`/etc/rc` 在值为 1 时检查 `/mnt/userdata/bin/<程序>`，缺失会复位该键并重启设备；默认分支则无条件启动 FOTA 服务）。注意：升级服务可连接外部服务器并下载安装程序，存在安全与隐私风险，请仅使用可信服务器。
- **QRZL 云控配置（`-o qrzl`，qrzl_app 普通 / qrzl_vsim 云卡）**：仅在 `z39webd` 带 `-o qrzl` 启动时开放（安装器在 QRZL SDK 设备上自动附加 `-o qrzl`；`/optimize/status` 返回 `profile:"qrzl"`、`remote:"qrzl"`、`fota:false`，不修改任何 NV）。启动时依次探测普通云控程序 `qrzl_app`（`/mnt/oem/bin/qrzl_app`、`/bin/qrzl_app`、`/sbin/qrzl_app`、`/usr/bin/qrzl_app`，对应 MZ805 / DL801 `/mnt/oem/bin/qrzl_app` 与 DZ801 `/bin/qrzl_app`）和云卡程序 `qrzl_vsim`（`/mnt/oem/bin/qrzl_vsim` 等，对应 MZ804 云卡机型），`variant` 返回 `app`/`vsim`、`client` 返回程序路径、`version` 取 NV `qrzl_version`。字段集合取本机 NV 中存在的 QRZL 参数模板键（扫描 `nv show` 的 `qrzl_*`/`vsim_*` 行）与 qrzl_app/qrzl_vsim 二进制实际引用字符串的并集；只要存在 `qrzl_cloud_protocol_type` 即显示完整的协议/上报类型/HTTP/MQTT 配置组（各变种二进制实现不同，但共享同一套 NV 模板）：
  - 云控协议 `qrzl_cloud_protocol_type`：`NONE`/`HTTP`/`MQTT`/`XUNYOU_MQTT`/`XLX`/`HMM_MQTT`/`QC_HTTP_POST`/`CS_HTTP`（空值表示未设置）；上报类型 `qrzl_cloud_http_request_type`：`QICHENG`/`XUNJI`/`MY`/`LD`/`JIULING`/`XINPU`/`XUNYOU`；HTTP 请求地址 `qrzl_cloud_http_path`、请求间隔 `qrzl_cloud_request_interval_time`（秒，0/空由程序回退 300）、CS 结果上报地址 `qrzl_cloud_http_cs_result_path`；MQTT 类型 `qrzl_cloud_mqtt_type`（`MQTT_TYPE_1`/`KY`/`XUNYOU`）与 `qrzl_cloud_mqtt_server`/`username`/`password`；
  - `vsim_cloud_ip`/`vsim_cloud_port`（云卡平台服务器/端口，仅在探测到云卡程序 `qrzl_vsim` 或其二进制引用 `vsim_cloud_ip` 时显示，程序中缺省 `dmp.momi-iot.com:80`）；
  - `qrzl_cloud_authentic_switch`（二次认证/认证门户开关）、`qrzl_user_net_disconn`（断开用户网络）、`qrzl_limit_down_speed`/`qrzl_limit_up_speed`（tc 限速 Kbps，程序同步写 `tc_enable`/`tc_uplink`/`tc_downlink` 并调用 `/sbin/tc_tbf.sh`）、`qrzl_ota_check_update_status_url`（OEM OTA 检测地址）、`qrzl_lte_band_auto_switch`（自动切频）。
  - 变种逆向结论：MZ805 `qrzl_app`（v1.1_20250917，183344B，md5 `ece486539521fe193c41920a215a43af`）只在 `sub_AF3C` @0xaf3c 读取 `qrzl_cloud_protocol_type`（`strlen==0` 或 `"NONE"` 不启动业务云控线程，其它任意值启动新讯 MQTT 线程 `sub_15850` → `sub_13C00` 访问固定 `http://iotcloud.xywlhlh.com/iot/device/report/config` 取 broker 参数），不引用上报类型/HTTP/MQTT 等键；MZ804 `qrzl_vsim`（262372B，`v1.1_20260707`）无协议/上报类型键，仅 `vsim_cloud_ip/port` + findConfig 返回的 `tcpIp`/`tcpPort`/`httpIp`/`httpPort`/`heartBeatTimes`/`flowUploadTimes`（HTTP+TCP 云卡业务）；DZ801 / mz804-honyu `qrzl_app`（629736B）`sub_A910` @0xa910 按协议值分派 `HTTP`（`sub_E3CC` @0xe3cc → `qrzl_cloud_http_request_type` 上报类型，XUNJI/MY/LD 通过 findConfig 的 tcpIp/tcpPort 建 TCP 上报，XINPU/XUNYOU/JIULING/QICHENG 为 HTTP GET 上报）、`MQTT`（`sub_1029C` @0x1029c，`MQTT_TYPE_1`/`KY`，KY 为 `mifiiot/%s/client` 主题）、`XLX`（`sub_12814` → `gate.xlxpro.com` TCP）、`HMM_MQTT`（`sub_13884`）、`QC_HTTP_POST`（`sub_143A4` → `sub_13A00` JSON POST）、`CS_HTTP`（`sub_1523C` 需 `qrzl_cloud_http_path` + `qrzl_cloud_http_cs_result_path`，按 `cs_day/month_netlimit_arr` 达量触发）；DZ801_MY_250930 `qrzl_app`（510680B）只区分空/`NONE` 并读取 `qrzl_cloud_http_path`/`qrzl_cloud_request_interval_time`（XUNJI TCP 上报）；DL801 `qrzl_app`（120904B）无协议/上报类型键。
  - 六个 qrzl 二进制（MZ805/MZ804 vsim/DL801/DZ801/DZ801_MY/mz804-honyu）中均未发现“QRZL 自家 TCP 日志上传”相关的 NV 键或实现（仅 MZ804 vsim 与 DL801 读取日志级别 `qrzl_log_level`；所有变种另有中兴原厂 `/bin/zte_log_agent` zcat 日志代理，读 `/dev/logcat_printf`、`/dev/cplog`、`/dev/logcat_printk` 并向 socket 客户端输出，非 QRZL 组件且不读 NV 配置）。
  - 不修改 `jh_*`（DL801 的 `jh_boot` 等）及其他非 QRZL 组件 NV。各变种固定写死在程序中的设备控制地址 `http://devcontrol.szqrzl.com/api/device_push/status` 不可通过 NV 修改（下发关机/`limitDownSpeed`/`limitUpSpeed`），`qrzl_cloud_protocol_type=NONE` 仅关闭业务云控线程，设备控制线程仍会随程序启动运行。
  - 程序仅在启动时读取 NV，且原厂 `/etc/rc` 在部分变种无条件启动 qrzl_vsim/qrzl_app（MZ805 原厂 rc 无启动段）、没有原厂开关键，因此启用/禁用由 `/etc_rw/z39_qrzl.conf`（`enabled=1/0`，文件不存在时保持原厂开机行为）控制：保存时写入所选 NV 并 `nv save`、记录状态文件、结束现有 `qrzl_app`/`qrzl_vsim` 进程并在启用时重新拉起；`z39webd` 开机后按状态延时执行——禁用时延时 15 秒再查杀原厂启动的进程（过早查杀会导致 MZ805 反复重启，MZ805 内核层没有相关校验），启用且未运行则延时 8 秒拉起。运行日志为 /proc 快照（首行 `[qrzl] prog=... variant=app|vsim enabled=-1|0|1 pid=...`，运行中显示 cmdline/status/wchan/线程/fd 及全部 QRZL 相关 NV，未运行显示 `(not running)`）。页面仅在运行中显示日志行，说明文字提示固定设备控制地址与云控风险。
- **ALK 云控配置（`-o alk`，iccid_check）**：仅在 `z39webd` 带 `-o alk` 启动时开放（安装器在 `zcgmi=ALK` 或存在 `iccid_check` 的 ALK SDK 设备上自动附加 `-o alk`；`/optimize/status` 返回 `profile:"alk"`、`remote:"alk"`、`fota:false`，不修改 NV）。启动时依次探测 `iccid_check`（`/bin/iccid_check`、`/sbin/iccid_check`、`/usr/bin/iccid_check`、`/usr/sbin/iccid_check`、`/mnt/oem/bin/iccid_check`、`/mnt/userdata/bin/iccid_check`），`client` 返回程序路径；`/remote/status` 的 `variant` 区分两种变种：
  - **NV 配置型（`variant:"nv"`，如 MZ803 v2.1，45292B，md5 `61f3d0354008c39c7feb2dbc735f83bf`）**：`iccid_check` 通过 `nv_get_item("ro", ...)` 读取 `alk_serverhost`（服务器域名，64B）、`alk_serverport`（HTTP 端口，32B）、`alk_servertport`（模板保留 TCP 端口，当前程序未引用）与 `alk_serverpath1..9`（接口路径，64B；当前程序仅调用 1 findConfig / 2 deviceState / 3 uploadDeviceInfo / 4 flowUpload，5..9 只在辅助函数中支持但未调用）。字段以 ro NV 命名空间中实际存在的键为准（`caps` 按 `serverhost`/`serverport`/`servertport`/`serverpath1..9` 返回；NV 服务不可达时回退为二进制引用字符串）。这些键位于 ro 分区，与 `/bin/nv get/set` 使用的 cfg 命名空间相互独立，保存时由 z39webd 直接向 NV 服务（SysV 消息队列 key 4134，请求 tid/seq/op/param/namespace/key/value，op 0 get / 1 set / 6 commit，与 `libnvram.so` 协议一致）写入 ro 命名空间并 `commit ro` 持久化到 `/etc_rw/nv/main/ro`。页面字段：服务器域名、服务器端口、TCP 端口（模板键）、接口路径 path1..path9（仅存在的键显示并提交）。
  - **硬编码型（`variant:"hardcoded"`，如 MZ803 V3.0-YT-135，26436B，md5 `e586b911192260aa7b27924d4ee5e911`）**：程序不引用任何 `alk_server*` NV 键，服务器地址与 Basic 认证直接写死在二进制中（该版本为 `http://aleka.api.sentry.bs-iot.com/v1/startup_event`，授权头 `Authorization: Basic base64("aleka:Alk@2024")`；启动后 POST 设备信息 JSON 并接收限速/切卡等指令）；`/remote/status` 的 `hardcoded_url` 返回从二进制提取的第一个 http(s) 地址（跳过单独出现的 `http://` 解析字面量），页面只读显示，仅支持启用/禁用。LKS / z.19740912_3.2 等其它硬编码变种（30200B，md5 `7c953a73f7afd1877e3afcd383e2d565`）同样按硬编码型处理（其 `alk_sim_auto_*`/`alk_ping_mqtt_sleep` 等键不属服务器配置，本页不涉及）。
  - 两种变种的 `main()` 均以 ro NV `factory_flag`（值为 `"0"` 直接退出）与 `test_flag`（值为 `"1"` 直接退出）门控（实测设备 ro 文件为 `factory_flag=1`、`test_flag=0`），本页不修改这两个键。原厂 `/etc/rc:221` 无条件 `iccid_check &` 且无原厂开关键，启用/禁用由 `/etc_rw/z39_alk.conf`（`enabled=1/0`，文件不存在时保持原厂开机行为）控制：保存时写入所选 ro NV 键并提交、记录状态文件、结束现有 `iccid_check` 并在启用时重新拉起；`z39webd` 开机后按状态延时执行——禁用时延时 5 秒后查杀原厂启动的进程（1.5 秒后重复一次确保退出），启用且未运行则延时 8 秒拉起。运行日志为 /proc 快照（首行 `[alk] prog=... variant=nv|hardcoded enabled=-1|0|1 pid=...`，运行中显示 cmdline/status/wchan/线程/fd，未运行显示 `(not running)`，并列出 ro NV 的 `alk_*` 值及 `factory_flag`/`test_flag`）。
- **频段锁定**：读取支持/已锁/驻留频段，写入 `AT+ZLTEBAND` 并回读校验 + `CFUN=0/1` 复位；若固件 `AT+ZLTEBAND?` 返回默认全频段掩码（`B1,B2,B3,B4,B5,B7,B8,B12,B13,B17,B20,B25,B26,B28,B34,B38,B39,B40,B41,B66`）则视为未锁定（`locked` 返回空字符串，页面显示“未锁定”且不勾选任何频段）
- **小区锁定**：读取当前小区与锁定状态，`AT+ZLTELC` 锁定/解锁 + 回读校验
- **附近小区**：单次触发 `AT+ZSCISCAN=?`、低频轮询 `AT+ZNCELLINFO?`（2 秒/最长 60 秒）、结果缓存与平滑耗时估计
- **命令调试**：`/debug/at`（由 z39webd 内置 AT 通道直接经 SysV 消息队列与 farps 通信，不依赖 `/bin/gsmtty` 或 `libatutils.so`；首次请求自动探测两套 farps 协议——旧协议请求 `0x152d`/应答 `0x152f`（MZ805 / UZ901 等），DEMO 固件请求 `0x152e`/应答 `0x1530`（如 `WZ2_CN_XX_TH_P42U05_W_09_20230605`），探测成功后缓存）与 `/debug/shell`（`/bin/sh -c`，输出上限与超时控制）
- **网卡配置**：USB 模式（user/debug/factory/amt）、functions 组合（网卡/DIAG/ADB/SERIAL/ACM）、网卡类型（RNDIS/ECM/MBIM，写 NV `select_type` + 立即重枚举）
- **adbd 控制（模组设置）**：显示 adbd 运行状态；adbd 开关（关闭 `killall adbd`，开启 `killall adbd` 后以子 shell `sh -c 'adbd &'` 后台启动，不阻塞守护进程）；无线 ADB 开关（开启时把 NV `service.adb.tcp.port` 与 `persist.adb.tcp.port` 写入端口，关闭时将两者置空，端口输入框禁用不可填写）与无线 ADB 端口（1-65535）；保存时写入 NV 并 `nv save`，随后重启 adbd 生效；接口 `GET /adbd/status`、`POST /adbd/set`
- **独立 Web 控制台**：`web/console/`（原生 HTML/CSS/JS，无外部依赖，方案 F 深青侧栏布局，主色 `#39C5BB` 可配置），由 `z39webd` 在 39 端口直接静态提供；首次访问需使用设备管理密码登录（登录页与原厂 Web 共用登录态，含可配置欢迎语/提示/头像与登录页背景，图片在浏览器端自动压缩后上传），包含模组设置、频段锁定、小区锁定/邻区搜索、命令调试、网卡配置、升级控制（`-o remo` 且检测到 FOTA 服务时显示，位于远控配置标签之前）、远控配置（szxf、REMO DM/MQTT、QRZL 云控或 ALK 云控可用时显示，含 DM连接配置 / MQTT连接配置 / 二次认证配置 / QRZL云控配置 / ALK云控配置）、登录页管理与关于页面（各功能字段顺序与帮助文案与改造版原厂 Web 页面一致）；各页帮助默认收起，点击“查看帮助”展开/“收起帮助”折叠；升级控制页与远控配置页仅在各程序运行中显示运行日志，未运行时隐藏日志行；控制台登录后每秒轮询 `/auth/status`（与 ZTE 原厂登录页一致），当会话因 600 秒空闲超时、被其他设备/网页登录挤出或原厂 Web 退出而失效时，弹出 ZTE 同款提示框“您的帐户已退出，请重新登录。”（标题“提示”，仅“确定”按钮），确认后返回登录页；主动点击“退出登录”不弹窗。登录失败记次与原厂一致：最多允许输错 5 次，每次失败弹出“密码不正确！您的剩余尝试次数：N。”，第 5 次失败弹出“您已经输错 5 次。请 5 分钟后再试。”并在登录框上方以红框显示“你的账户被锁定。剩余时间：mm:ss”倒计时（每秒与 `/auth/status` 同步）；锁定期间点击登录不发请求并弹出“您的账户已被锁定。请稍后再试。”，刷新页面仍会恢复锁定提示，300 秒锁定到期后自动解除，登录成功或锁定到期后计数复位。
- **运行时 Web 优化（`-o/--optimize <profile>`）**：启动时通过 `/bin/nv set` 把指定 SDK 原版 Web 的重复功能开关置 0（`szxf`：`band_select_enable=0`、`cstm_webui_bandselect=0`、`cstm_webui_imei=0`、`cstm_webui_ttl=0`，关闭原版频段选择 / IMEI 设置 / TTL 设置）；`remo`/`remo-a`/`remo-b`/`remo-c` 与 `qrzl`、`alk` 不修改 NV，仅记录 profile 以启用对应的远控/云控配置；配合 `web/hook/` 外挂时原版 AT 命令框与残留的「频段选择」侧栏入口也会被隐藏
- **CLI 扩展**：GNU 风格短/长选项（`--help`、`--version`、`--port`、`--s/--serve`、`--optimize`、`--ignore-lock`、`--lock-file`）、单实例文件锁
- 所有外部命令带 5 秒超时并杀掉进程组，AT 请求带超时并回收消息队列，避免单线程服务被挂死的子进程阻塞

## 模块说明

### 后端（daemon/）

| 文件 | 职责 |
|---|---|
| `daemon/z39.h` | 公共类型、系统调用号、结构体与跨模块声明 |
| `daemon/util.c` | 原始系统调用封装、内存/字符串/路径工具、JSON 转义、参数解析 |
| `daemon/proc.c` | 子进程执行与输出捕获（超时/输出上限/进程组清理） |
| `daemon/auth.c` | 复用原厂 goahead NV 登录态鉴权；`auth_peek` 被动检查（`/auth/status` 轮询不续期），`auth_ok` 在受保护请求成功时刷新 `user_login_timemark` 实现 600 秒滑动空闲超时（会话时间戳按 epoch / uptime 双时钟有效性判定，不依赖 1e9 阈值，RTC 未 SNTP 同步的 1987/2000 年时钟同样有效）；原厂同款登录失败记次与锁定（NV `psw_fail_num_str` 从 5 递减、`last_login_time` 记录尝试时间，5 次失败后锁定 300 秒，运行时 NV 不 `nv save`） |
| `daemon/baseband.c` | SN/IMEI/MAC 读写、`/dev/cpnv` 与 nvrofs 操作 |
| `daemon/band.c` | AT 辅助、频段锁定 |
| `daemon/cell.c` | 小区锁定、邻区扫描后台任务与缓存 |
| `daemon/debug.c` | AT 输出清理、调试输出缓冲 |
| `daemon/nic.c` | USB 模式/functions/网卡类型切换与 NV 持久化 |
| `daemon/http.c` | 极简 HTTP 响应、二进制响应与 CORS 头 |
| `daemon/loginpage.c` | 登录页/主题配置读写（`/etc_rw/z39web_login.conf`）、头像与登录页背景保存与读取（`/etc_rw/z39web_avatar`、`/etc_rw/z39web_bg`） |
| `daemon/optimize.c` | `-o/--optimize <profile>` 运行时优化：按 profile 把原版 Web 重复功能 NV 置 0（仅 `szxf`），`remo`/`remo-a/b/c` 与 `qrzl`、`alk` 不修改 NV，并记录当前生效 profile（`optimize_active()`） |
| `daemon/ttl.c` | TTL 读取/应用与启动恢复（NV `ttl_value`、`/etc_rw/z39web_ttl`、`ip_default_ttl`、iptables mangle 规则） |
| `daemon/remote.c` | 远控配置：后端判断（`remote_mode`：szxf / REMO DM / QRZL，`remo-a/b/c` 强制定代）；szxf NV 四项读写与 `ps` 探测 `/bin/terminal_mgmt`；REMO DM 三代自动识别（宿主二进制特征：`guanghetong_ftse`→C、`dm switch is off`→B、仅 `[REMO_dm]`→A）、`remo-a/b/c` 覆盖、NV 读写（`remo_dm_switch`/`remo_dm_main_enable`/`remo_dm_request_host`/`remo_dm_request_path`/`remo_dm_request_port`/`remo_dm_disable`/`zte_wifi_pwd` + `nv save`）、MD5 校验值计算、`/etc_rw/func_nv` 镜像（C）、5468（A）/5469（B/C）消息队列、宿主 `zte_ufi`/`zte_mifi`/`zte_cpe`/`zte_dm` 与外部 `remo_dm_main` 进程探测；REMO MQTT 特征检测（`/bin/remo_mqtt_dev` 等客户端与 `libmqtt_client.so`）、7 项 NV 读写与 `nv save`、`/etc_rw/z39_mqtt.conf` 开关、客户端重启与开机阻止、`/proc` 运行日志（进程/fd/端口连接）；REMO 二次认证特征检测（`xinxun_auth`/`xinxun_auth_zk`）、`xinxun_auth_switch`/`auth_custom_host`/`auth_custom_path`/`auth_whitelist<slot>` 读写、`auth_local_switch=0`、MAC DROP 规则清理、客户端重启与 `/proc` 运行日志；REMO FOTA 特征检测（`guanghetong_ftse`/`remo_fota_se` 等）、`fota_request_host`/`fota_request_port`/`fota_updateMode`/`fota_updateIntervalDay`/`fota_allowRoamingUpdate` 读写与 `nv save`、运行探测与 `/proc` + 5463 队列运行日志；QRZL 云控程序探测（`qrzl_app` 普通 / `qrzl_vsim` 云卡）、二进制能力扫描（13 项 `qrzl_*`/`vsim_*` 能力标记）、`/etc_rw/z39_qrzl.conf` 开关与开机启停、进程探测与 `/proc` + NV 快照运行日志、NV 写入（仅写入能力命中的键，不触碰 `jh_*`）；ALK 云控程序探测（`iccid_check`）、两种变种识别（NV 配置型 / 硬编码型）、ro NV 服务消息队列读写（`alk_serverhost`/`alk_serverport`/`alk_servertport`/`alk_serverpath1..9`，op get/set/commit）、硬编码 URL 提取、`/etc_rw/z39_alk.conf` 开关与开机启停、进程探测与 `/proc` + NV 快照运行日志 |
| `daemon/tm.c` | 远控进程管理与输出捕获：`--tm-supervise` 在伪终端（pty）中启动 `/bin/terminal_mgmt` 并把 stdout/stderr 写入 `/tmp/terminal_mgmt.log`（64KB 上限）；`tm_start`/`tm_stop`/`tm_starting`/`tm_log_tail` |
| `daemon/update.c` | 自动更新（OTA）：拉取仓库 `version` 获取版本号与更新链接，下载 `/etc_rw/ota.sh` 并以独立子进程执行（`ota.sh` 负责替换文件并重启 z39webd）；内置明文 HTTP/1.0 客户端（含 UDP DNS）、`wget`/`curl` 调用与 `--fetch` 下载辅助模式；`/etc_rw/z39_update.conf` 配置（url/repo/auto/delay/interval）、`/tmp/z39_update.state` 状态、主循环 poll 定时后台检查 |
| `daemon/routes.c` | 请求解析、路由分发与各接口处理 |
| `daemon/web.c` | 39 端口静态 Web 文件服务（默认根目录 `/etc_ro/z39_web`，`-s/--s` 可覆盖） |
| `daemon/main.c` | 监听 socket、主循环与 `_start` 入口 |
| `daemon/syscall.S` / `daemon/link.ld` | `syscall6`（ARM AAPCS 7 参数系统调用桥）与链接脚本（基址 `0x10000`） |

### Web 前端与外挂（web/）

| 路径 | 职责 |
|---|---|
| `web/console/` | 原创独立 Web 控制台：`index.html`、`css/style.css`、`js/app.js`、`favicon.svg`、`assets/head_cyan.png`（默认头像，第三方同人插画，仅作界面装饰，版权归原作者）；含“升级控制”页（`-o remo` 且 FOTA 服务可用时显示，位于“远控配置”之前）与“远控配置”页（szxf 或 REMO DM 可用时显示）；登录态每秒轮询并在会话失效（超时/被登出）时弹出 ZTE 同款“您的帐户已退出，请重新登录。”提示框后返回登录页；登录失败按原厂提示剩余尝试次数（最多 5 次），第 5 次失败后显示锁定剩余时间倒计时并在锁定期间拦截登录；「关于」页显示当前版本（`/auth/status` 的 `version`）与最新版本（读取仓库根目录 `version` 文件），仅展示版本号，不做升级提示，是否更新由用户自行决定；另提供开源协议文档地址（`LICENSE`）与 issues 反馈链接 |
| `web/hook/` | 原版 ZTE Web 外挂包：`js/z39ext/hook.js`、7 个功能模块（含 szxf / REMO DM 远控配置 `remote_config` 与 REMO FOTA 升级控制 `fota_config`）、`subpg/z39ext/*.html` 标准 ZTE 页面片段、`tmpl/z39ext/*.html` REMO/UFI 页面模板与 `install_hook.py`（不修改原版基础文件，仅向 `index.html` 注入一行脚本） |

### 安装器与文档

| 路径 | 职责 |
|---|---|
| `installer/src/Z39WebInstaller.cs` | Windows 安装器（.NET Framework 3.5 WinForms，深青主题界面 + 安装过程实时日志流 + CLI 模式 + 多设备按 IMEI 选择 + 无线 ADB 扫描（无 USB ADB 设备时枚举本机网卡默认网关的 5555 端口并 adb connect）+ AT 串口后门唤醒（USB/无线均不可用时弹窗选择 AT 串口，探测 rkill/zkill 后发送 adb tcp.port 与 adbd 唤醒命令）+ 在线版本更新检查；发现新版本时拒绝安装并引导前往 GitHub Releases） |
| `version` | 项目/安装器/设备更新版本号（无扩展名；首行为版本号如 `1.0.3`，后续行可放 `ota.sh` 更新链接）；`installer/build.sh` 取首行生成 `src/BuildInfo.g.cs`，安装器与 `z39webd` 启动时拉取仓库远端 `version`（Build 分支）比对，安装器发现新版本时禁止当前版本安装并提示前往 GitHub Releases |
| `installer/build.sh` | 读取根目录 `version`、编译安装器并组装 `installer/dist/`（`payload/bin`、`payload/web/{hook,console}`、`adb/`） |
| `installer/README.md` | 安装器发布结构、命令行与界面说明 |
| `docs/zx297520-usb-kernel.md` | ZX297520 USB 内核层能力调研与网卡类型实测记录（中文） |
| `build.sh` / `Makefile` | 后端构建入口（产物 `build/z39webd`） |

## 构建

需要 GNU Arm Embedded 工具链（测试版本 `arm-none-eabi-gcc 15.2.1`）：

```sh
./build.sh        # 或者：make；产物 build/z39webd
```

产物：`build/z39webd`（约 56 KB 静态 ELF，无 libc 依赖，仅原始系统调用）。

手动编译：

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

## 命令行选项

`z39webd [OPTIONS]`

| 选项 | 说明 |
|---|---|
| `-h`, `--help` | 显示帮助、版本与项目地址并退出 |
| `-V`, `--version` | 显示版本与项目地址并退出（同时兼容 `-v`） |
| `-p`, `--port <port>` | 监听端口，默认 `39`（`1-65535`） |
| `-s`, `--s <dir>` | Run web files separately：在监听端口上提供静态 Web 文件；省略时默认 `/etc_ro/z39_web`（独立控制台目录；目录不存在时除 API 外的请求返回 `not_found`），别名 `--serve` |
| `-i`, `--ignore-lock` | 忽略单实例进程锁（允许同时运行多个实例；别名 `--no-lock`） |
| `-f`, `--lock-file <path>` | 单实例锁文件路径，默认 `/tmp/z39webd.lock` |
| `-o`, `--optimize <profile>` | 运行时 profile 与 Web NV 优化：当前支持 `szxf`（把原版 Web 的重复/冲突功能 NV 置 0：`band_select_enable`、`cstm_webui_bandselect`、`cstm_webui_imei`、`cstm_webui_ttl`）、`remo`（不修改 NV，启用 REMO DM 远控配置并自动识别固件代际）、`remo-a` / `remo-b` / `remo-c`（不修改 NV，分别强制早期/中期/晚期 REMO DM 代际）、`qrzl`（不修改 NV，启用 QRZL 云控配置，管控 qrzl_app / qrzl_vsim 读取的 NV）以及 `alk`（不修改 NV，启用 ALK 云控配置，管控 iccid_check 读取的 ro NV / 显示硬编码型固定地址）；`-o szxf` 启用 szxf 远控配置、`-o remo*` 启用 REMO DM 远控配置并在检测到 FOTA 服务时开放「升级控制」页、`-o qrzl` 启用 QRZL 云控配置、`-o alk` 启用 ALK 云控配置（`/fota/*` 与 `/optimize/status` 的 `fota` 字段），未带对应 profile 时 `/remote/*` 与 `/fota/*` 返回 `not_supported` 且页面不显示入口；每次启动执行一次，未知 profile 报参数错误 |
| `--fetch <url> <file>` | 内部辅助模式：下载 `<url>` 到 `<file>`（供 ota.sh 在无 wget 的设备上使用；`http://` 走内置客户端，`https://` 需要系统 wget/curl），失败退出码 `1` |

- 长选项支持 `--opt value` 与 `--opt=value`，短选项支持 `-p 39` / `-p39` 等写法。
- 默认用 `flock(LOCK_EX|LOCK_NB)` 实现单实例：重复启动退出码 `4`，锁文件无法打开退出码 `5`，参数错误退出码 `2`。
- `--help` / `--version` 输出包含版本、项目地址、`zx297520_39_webd By punguin-32k` 以及版权与 GNU AGPL-3.0 许可证声明；守护进程每次正常启动时也会在日志开头输出同一份许可证声明（版权声明、无担保声明与协议地址）。

## 部署运行

需要 root 权限（debug 模式下 ADB 可用；USB 网络不可用时也可通过 `adb forward` 访问）：

```sh
adb push web/console/. /tmp/z39_web/
adb push build/z39webd /tmp/z39webd
adb shell 'chmod +x /tmp/z39webd; cd /tmp; sh -c "trap \"\" HUP; ./z39webd -s /tmp/z39_web >/tmp/z39webd.log 2>&1 < /dev/null &"'
```

- 监听 `0.0.0.0:39`；不带 `-s` 时静态根目录默认为 `/etc_ro/z39_web`（独立控制台目录）。该目录不存在时（例如只装了 `web/hook/` 外挂）除 API 外的请求一律返回 `{"result":"failure","error":"not_found"}`，不会回落到原版 `/etc_ro/web`。
- 在 szxf SDK 设备（`nv get zcgmi` 返回 `SZXF`，原版路由表含 `#band_selection`，如 F231）上可加 `-o szxf`（如 `./z39webd -o szxf`）：启动时把原版 Web 的 `band_select_enable`、`cstm_webui_bandselect`、`cstm_webui_imei`、`cstm_webui_ttl` 置 0，关闭原版频段选择 / IMEI 设置 / TTL 设置；同时启用 szxf “远控配置”功能（`GET /optimize/status` 返回 `profile:"szxf"`、`remote:"szxf"` 时接口与页面入口开放）；日志输出 `[z39webd] optimize szxf: <key>=0 ok`。
- 在 REMO 设备上以 `-o remo` 启动（如 `./z39webd -o remo`）：不修改任何 NV，仅把当前 profile 设为 `remo` 并启用 REMO DM 远控配置（`GET /optimize/status` 返回 `profile:"remo"`、`remote:"remo"`；日志输出 `[z39webd] optimize remo: active`）。远控后端选择以 `-o` profile 为准（`-o remo` 为 REMO DM，`-o szxf` 为 szxf，未带 profile 时不启用远控配置；安装器在 REMO/UFI SDK 设备上自动附加 `-o remo`）。
- 在 QRZL 设备上以 `-o qrzl` 启动（如 `./z39webd -o qrzl`）：不修改任何 NV，仅把当前 profile 设为 `qrzl` 并启用 QRZL 云控配置（`GET /optimize/status` 返回 `profile:"qrzl"`、`remote:"qrzl"`；日志输出 `[z39webd] optimize qrzl: active`）。程序探测、字段集合（NV 模板中的 `qrzl_*`/`vsim_*` 键与 qrzl_app/qrzl_vsim 二进制引用键的并集，存在 `qrzl_cloud_protocol_type` 时显示完整协议/上报类型/HTTP/MQTT 组）、启用状态（`/etc_rw/z39_qrzl.conf`，缺省跟随程序运行状态；开机禁用延时 15 秒查杀、启用延时 8 秒检查拉起）、固定设备控制地址 `http://devcontrol.szqrzl.com/api/device_push/status` 不可通过 NV 修改等行为见上文「QRZL 云控配置」；仅操作 qrzl_app/qrzl_vsim 的 NV，不触碰 DL801 的 `jh_*` 等其他组件（安装器在 QRZL SDK 设备上自动附加 `-o qrzl`）。
- 在 ALK 设备上以 `-o alk` 启动（如 `./z39webd -o alk`）：不修改任何 NV，仅把当前 profile 设为 `alk` 并启用 ALK 云控配置（`GET /optimize/status` 返回 `profile:"alk"`、`remote:"alk"`；日志输出 `[z39webd] optimize alk: active`）。程序探测、两种变种（NV 配置型 key 含 `alk_serverhost` 等 ro 键 / 硬编码型仅提取固定 URL）、ro NV 服务写入与提交、启用状态（`/etc_rw/z39_alk.conf`，缺省跟随进程运行状态；开机禁用延时 5 秒查杀、启用延时 8 秒检查拉起）等行为见上文「ALK 云控配置」；仅操作 `iccid_check` 的配置键，不修改 `factory_flag`/`test_flag` 与 `alk_sim_*` 等 SIM 状态键（安装器在 ALK SDK 设备上自动附加 `-o alk`）。
- 远控输出捕获：`/bin/terminal_mgmt` 为设备自带组件，安装器不安装也不替换它（旧版安装器曾推送的 `/sbin/terminal_mgmt` 包装脚本会在安装时清理）。`daemon/tm.c` 在 pty 中启动 `/bin/terminal_mgmt` 并捕获其 stdout/stderr 到 `/tmp/terminal_mgmt.log`（64KB 上限，`/tmp` 为 tmpfs，重启清空）：保存远控配置时通过同一 supervisor 立即重启/停止程序（`enabled=1` 先停旧进程再起新进程使新配置生效，`enabled=0` 终止进程）；开机时原厂 `/etc/rc` 在 `terminal_mgmt_enable=1` 时直接启动 `/bin/terminal_mgmt`，`z39webd` 启动约 3 秒后通过 `remote_boot_adopt` 接管——停止原厂直接启动的进程并以 pty supervisor 重新启动，以继续捕获输出；`/tmp/terminal_mgmt.time` 记录启动时间戳，3 秒内状态显示“启动中”。
- REMO DM 远控：`z39webd` 以 `-o remo`（或 `remo-a/b/c` 强制代际）启动时启用 `remote:"remo"` 后端（未带对应 profile 时不启用远控配置；安装器在 REMO/UFI SDK 设备上自动附加 `-o remo`）。早期固件（已实测 R1869X 的 `zte_ufi`）：DM 入口线程读取 `remo_dm_main_enable`，仅当其 `atoi` 值不等于 `1` 时才进入 DM 主循环（`msgget(5468, 0600|IPC_CREAT)`，等待网络与 SNTP 年份 ≥ 2020 后初始化并上报）；默认 `remo_dm_main_enable=0` 时 DM 线程已随开机启动，将其置 `1` 后重启设备不再创建 5468 队列；`remo_dm_switch` 在 `zte_ufi`/`goahead`/`libremo*` 与 Web 资源中均无引用（仅存在于 `default_parameter_user`），因此保存时两者同步写入（启用：`remo_dm_switch=1`、`remo_dm_main_enable=0`；禁用：`remo_dm_switch=0`、`remo_dm_main_enable=1`）。中期固件（逆向分析 MZ32S `新讯MZ32S_V1.2-Band135_原始Dump`：`zte_mifi` 652176B + `libremo_*` + `/bin/remo_fota_se`，NV main cfg 默认 `remo_dm_switch=` 空、`remo_dm_main_enable=0`、`remo_dm_request_host=tuisong.lienni.com`、`remo_dm_request_path=/xinxunpushapiyy/recv.do?`、`remo_dm_request_port=80`，即默认已启用）：`sub_DBC0` @0xdbc0 读 `remo_dm_main_enable`（str 0x70650）`atoi != 1` 才调用 `sub_6B5DC`；`sub_6B5DC` @0x6b5dc `cfg_get_item("remo_dm_switch")` 后 `strcmp(s,"0")==0` 直接打印 `[remo_dm] %s dm switch is off` @0x6b5fe 返回，否则 `msgget(5469, 896)` @0x6b60e（注意队列键为 5469），空/缺失 switch 视为非 0 继续运行；`sub_6AC78` @0x6ac78 要求 host/path/port 三者均非空，否则 `server address init fail`。晚期固件（逆向分析 `mz32w_v2.1-http`：`zte_mifi` 666340B + `libremo_*` + `/bin/guanghetong_ftse`，含 `[GUANGHETONG]` DM 日志）：`sub_DD00` @0xdd00 读 `remo_dm_main_enable`（str 0x72744）`atoi != 1` 调用 `sub_6D6F0`；`sub_6D6F0` @0x6d6f0 虽 `cfg_get_item("remo_dm_switch")`（str 0xa3a40）但结果未使用（反汇编 0x6d6f8 调用后直接 0x6d704 `movw r0,#5469; blx msgget`，无 strcmp），随后 `msgget(5469,896)`，因此写 `remo_dm_switch=0` 无法停止 DM；`sub_6CC10` @0x6cc10 读取 host/path/port 与 `zte_wifi_pwd`（str 0xa33b6），任一项为空、`strlen(zte_wifi_pwd)!=32` 或 `MD5("xinxun"+host+"xinxun"+path+"xinxun"+port+"566")`（str 0xa33c3）大写十六进制与 `zte_wifi_pwd` 不匹配时，`snprintf` 回退到内置 host/path/80（文件偏移 0x9a0a6 处字符串 `cccccc-v2.ccica-ccc.xom`、`/miffuck/httfuck/xx?`，为固件混淆后的内置域名）；`sub_6CDF0` @0x6cdf0（report_headle）开头读 `remo_dm_disable`（str 0xa3427），等于 `"1"` 时打印 `... is not ok!` 并 return -1，完全跳过 HTTP 上报；`libatext.so` 的 `xinxun_write_dmkey` @0x45fc（注册 AT `XWDMKEY=`，`ext_amt_regist` @0x5294 xref 0x52fa/0x5302）同样按该公式校验参数，匹配才 `cfg_set("zte_wifi_pwd", arg); cfg_save` 并回 `XWDMKEY SUCCESS`，否则错误 8003；`mz32w_v2.1-http` 该镜像 NV 被改为 `remo_dm_request_host=1.2.3.5`、`remo_dm_request_path=/fuckyou`、`remo_dm_request_port=80`、`zte_wifi_pwd=A9B9FCEF72EC93DC25E7E6FB25C4E63F`（实际 MD5 应为 `1E80EC8DF45B5924CFCC2CFC5F382497`），校验失败即触发内置域名回退，这正是“关闭外连服务器行为抵抗”的原因。晚期 mqtt 变体（`MZ32WCA_CN14_XDMPTZ_ZXDF_P42U28_W_177_20260109`：`zte_mifi` 668464B + `libght_*`/`libguanghetong_*` + `/bin/guanghetong_ftse`）：`zte_mifi` 含 `guanghetong_ftse` 与 `AT+ZVSIM`（`sub_4E654` @0x4e654 将 `remo_dm_request_host/path` 重置为 `xinxun-v2.china-m2m.com` / `mifiapi/httpapi/yy?` 或 `outv2.china-m2m.com` / `mifiapi/httpapi/other?` 后 `cfg_save+reboot`）、`sub_48790`/`sub_49A48` 读写 `remo_dm_switch` 并经 `sub_49838` 镜像 `/etc_rw/func_nv/<key>`，但无 `remo_dm_main_main`（无内置 DM 引擎），`/etc/rc:183` 在 `remo_dm_main_enable==1` 且 `/mnt/userdata/bin/remo_dm_main` 存在时启动外部 DM（缺失则复位 0 并重启）；`remo_board_sn=12025051334043`。`z39webd` 因此按宿主二进制单遍扫描特征（`guanghetong_ftse`→C、`dm switch is off`→B、`remo_dm_switch` 引用→B/C、仅 `[REMO_dm]`→A，`/etc/rc` 含 `guanghetong_ftse` 兜底）自动识别代际，`/remote/status` 增加 `gen` 字段，并支持 `-o remo-a/b/c` 强制指定；`enabled` 按各代真实开关语义计算（A：`main_enable!="1"`；B：`main_enable!="1" && switch!="0"`；C 内置引擎：`main_enable!="1" && disable!="1"`；C 外部引擎变体：`disable!="1" && (switch=="1" 或缺失 switch 时 main_enable=="1")`）；`state` 优先外部 `remo_dm_main` 进程，其次要求已启用且宿主二进制含内置 DM 引擎、对应代际消息队列（A：5468，B/C：5469）存在且宿主进程存活（不再把禁用态误报为运行中）。host/path 可为空或长度上限 127 字节，端口可为空或 1-65535；保存只写 NV 并 `nv save`，重启后生效。
- 升级控制（REMO FOTA 服务）：MZ32W mqtt 的 `/bin/guanghetong_ftse`（35456B）与 MZ32S 的 `/bin/remo_fota_se`（33732B）为同一套 FOTA 客户端（仅日志前缀与依赖库不同；MZ32W http 为 35104B 的 `guanghetong_ftse`）。主函数 `sub_9720` @0x9720：`msgget(5463,896)`，等待网络后调用 `sub_A27C` @0xa27c 读取 NV `fota_request_host`/`fota_request_port`（任一为空或缺失则使用内置 `www.serverfortest.top` / 54717）、`imei`、`cr_inner_version`、`remo_fota_dev_type`，拼接请求 `/new_fota/?devtype=%s&imei=%s&version=%s&hwid=%d&appflag=1`；主循环 `msgrcv` 接收命令（3=下载安装，0/其他=检测新版本），写 NV `fota_current_upgrade_state`（idle/downloading/prepare_install）、`fota_new_version_state`（idle/no_new_version/has_optional/bad_network）、`fota_upgrade_selector`（none）、`fota_shell_name` 及 `<app>_enable` 等，解析 `downloadurl=..&&ecc=..&&auto=..&&fota_type=..||seed=..` 并按 `Fota_App`/`Fota_Thread`/`Fota_Shell`/`Fota_Revert`/`Fota_Shell_Reset` 处理下载/解密/执行。`/etc/rc` 中该服务“面子改名”但开关键沿用：MZ32W mqtt `/etc/rc:651-662` 与 MZ32S `/etc/rc:649-660` 均读 `remo_fota_se_enable`，等于 `1` 时检查 `/mnt/userdata/bin/<程序>` 存在才后台启动，否则 `nv set remo_fota_se_enable=0; nv save; reboot`，`else` 分支无条件 `guanghetong_ftse &` / `remo_fota_se &`；MZ32W http `/etc/rc:201` 直接 `guanghetong_ftse &`。`fota_updateMode`（1 自动检测开 / 0 关）、`fota_updateIntervalDay`（天）、`fota_allowRoamingUpdate`（0/1）由原厂 goahead 的 `SetUpgAutoSetting`（`UpgMode`/`UpgIntervalDay`/`UpgRoamPermission`）读写；`fota_need_user_confirm_update`/`download`、`fota_version_force_install`、`fota_test_mode`、`fota_upgrade_result` 等键仅存在于默认参数/状态，未在原厂 OTA 页面暴露，本页也不改动。MZ32W 的 `zte_mifi` 另有 FOTA 进程监控线程 `sub_4FF48` @0x4ff48：每 60 秒调用 `sub_4FED4` @0x4fed4 执行 `ps -ef | grep guanghetong_ftse | grep -v grep`（格式串与程序名位于文件偏移 0x8b238 附近），服务缺失时跳出循环并由 `sub_4FF20` @0x4ff20 在计数 ≥0x1F 时执行 `system("reboot")`，因此 z39webd 的升级控制只读写 NV、绝不停止或重启 FOTA 进程；保存后页面提示修改服务器/端口需重启设备生效。
- 浏览器访问 `http://<设备IP>:39/`，首次进入需登录（设备管理密码，默认 `admin`，与 goahead Web 共用 NV 登录态）；登录页提示“在原有web登陆后直接访问39web可以无需登录 / 此处登陆也会登陆原web”。
- 登录页配置（欢迎语称呼、登录提示、主题色、整面斜纹开关、头像、登录页背景）可在登录后于「登录页管理」中修改并实时预览，配置持久化在 `/etc_rw/z39web_login.conf`（/etc_rw -> /mnt/userdata/etc_rw）、`/etc_rw/z39web_avatar` 与 `/etc_rw/z39web_bg`；头像（最大边 512）与背景（最大边 1280）由浏览器端画布自动缩放并重编码为 JPEG 后上传（分别控制在 180KB / 300KB 以内，服务端上限 200KB / 320KB）。
- 日志写标准输出（上面重定向到 `/tmp/z39webd.log`）；重新运行前先 `killall z39webd`；`/tmp` 在重启后清空。

### squashfs rootfs（NV path_sh/path_ro 重定向安装）

squashfs 设备（如部分 MZ805 / UZ901 机型，`/dev/root on / type squashfs (ro,...)`）的 rootfs 只读，无法 `mount -o remount,rw /`。安装器对 squashfs 设备自动改用 NV 重定向方式安装（无需重打包固件；Windows 安装器与 `--auto-install` 均支持）：

- **重复安装检查**：安装器在检测设备与安装前扫描只读 squashfs 固件内置组件（`/usr/bin|/bin|/usr/sbin/z39webd`、`/etc_ro/z39_web/index.html`、`/etc/rc` 中的 z39webd 启动项、原始 Web 的 `js/z39ext/hook.js` 或已注入 hook 的 `index.html`；重定向安装生效时改查 `/etc_rw/orig_web` 以避免把重定向文件误判为固件内置）。仅当命中固件内置标记时判定为重复安装（如已集成 z39webd 的定制 MZ805 固件）：扩展/控制台状态显示「已固化（固件内置）」，提示栏警告禁止重复安装；点击「安装 Web 扩展」弹出「无法重复安装」对话框列出检测结果并拒绝（不执行任何写入，也不弹出安装确认框），并提示刷回未集成 z39webd 的原始版本固件（还原到原始版本）；「卸载 / 恢复」同样弹出「无法卸载」并拒绝。`/etc_rw` 下的重定向安装/残留不再阻止重装（检测日志会注明，重装时安装器自动清理并重建 `/etc_rw` 目录；仅重定向安装生效且无固件内置时状态显示「已安装」，可正常重装或点击「卸载 / 恢复」还原）。`--auto-detect` 输出检测明细，`--auto-install` 对固件内置设备直接拒绝并以 `RESULT=FAIL` 退出。

- 设备 NV 提供 `path_sh`（默认 `/sbin`）与 `path_ro`（默认 `/etc_ro`）。`nv set path_sh=/etc_rw/sbin/`、`nv set path_ro=/etc_rw/etc_ro/` 后执行 `nv save` 可让固件脚本/组件从可写的 `/etc_rw`（→ `/mnt/userdata/etc_rw`，jffs2 空间）读取对应目录（不是真正的挂载，只是路径重定向，跨重启生效）。
- 重定向后设备不再读取原目录内容，安装器因此在 `/etc_rw/sbin` 与 `/etc_rw/etc_ro` 建立镜像：原文件/目录全部 `ln -s` 软链接回原位置（`/etc_rw/sbin/xxx -> /sbin/xxx`、`/etc_rw/etc_ro/xxx -> /etc_ro/xxx`），只有需要修改的文件才复制并注入，节省 jffs2 空间：
  - `/etc_rw/sbin/`：除 `global.sh`、`rm_dev.sh` 是“原文件 + 追加 z39webd 启动段”的副本外，其余条目均软链接到 `/sbin/*`；`z39webd` 放在 `/etc_rw/sbin/z39webd`（`/usr/bin` 在 squashfs 上不可写）。`z39webd` 的 AT 收发直接内置于守护进程（`daemon/at.c`，按 SysV 消息队列协议与 farps 通信，不依赖固件是否存在 `/bin/gsmtty` 或 `libatutils.so`），因此 REMO / R1869X 等缺少 `gsmtty` 的固件同样具备完整 AT / 频段 / 小区 / 调试 / 网卡功能。
  - `/etc_rw/etc_ro/`：原 `/etc_ro` 顶层条目软链接到 `/etc_ro/*`（`web` 除外）；`/etc_rw/etc_ro/web/` 为真实目录，`index.html` 为复制并注入 `hook.js` 的副本，其余条目软链接到 `/etc_rw/orig_web/*`；`js/`、`subpg/`、`tmpl/` 为真实目录（原有条目逐个软链接到 `/etc_rw/orig_web/{js,subpg,tmpl}/*`，并放入 `z39ext/` 外挂文件）；原版 Web 为 REMO/UFI 结构（存在 `tmpl/`）时额外推送 `tmpl/z39ext/*.html` 页面模板；独立控制台放在 `/etc_rw/etc_ro/z39_web/`。
- 开机启动：安装器把启动段追加到 `/etc_rw/sbin/global.sh`（固件脚本通过 `$path_sh` 在开机时加载）以及 `/etc_rw/sbin/rm_dev.sh`（兼容通过 `$path_sh/rm_dev.sh` 启动的固件），由 `/tmp/z39webd.boot.done` 保证只执行一次：先 `mount -o bind /etc_ro/default/default_parameter_user` 挂载恢复出厂固化覆盖文件，再 `mount -o bind /etc_ro/web /etc_rw/orig_web` 保留原始 squashfs Web 文件路径（避免软链接指回被覆盖的 `/etc_ro/web` 形成循环），再 `mount -o bind /etc_rw/etc_ro/web /etc_ro/web` 让原版 goahead（Web 根硬编码 `/etc_ro/web`，不读取 `path_ro`）提供重定向后的 Web 目录，最后启动 `/etc_rw/sbin/z39webd -s /etc_rw/etc_ro/z39_web`（szxf SDK 自动加 `-o szxf`，REMO/UFI SDK 自动加 `-o remo`，QRZL SDK 自动加 `-o qrzl`，ALK SDK 自动加 `-o alk`）。
- 恢复出厂固化：恢复出厂由 `zte_ufi` 执行 `cfg_reset()`（清空 `cfg` 并从 `/etc_ro/default/default_parameter_sys`、`default_parameter_user` 重新加载默认值，其中 `path_sh=/sbin`、`path_ro=/etc_ro`），`/mnt/userdata` 与 nvrofs 本身不会被清除。安装器把原 `default_parameter_user` 复制到 `/etc_rw/z39_bak/default_parameter_user.z39` 并在末尾追加 `# z39web_nv_override`、`path_sh=/etc_rw/sbin/`、`path_ro=/etc_rw/etc_ro/`，开机钩子与安装完成时将其 bind 挂载到 `/etc_ro/default/default_parameter_user`；恢复出厂时 nvserver 重读该文件即得到覆盖后的路径值并写回 `nv/main/cfg` 与备份，重启后重定向与安装自动恢复（已实测连续多次恢复出厂仍保持安装）。nvrofs（`/mnt/nvrofs/nvroall.bin`）在恢复出厂前后字节一致，但固件没有通用的 nvrofs→cfg 加载器（仅 `nv_init` 读取固定的少数 item），因此不用于保存 `path_sh`/`path_ro`。
- 整包压缩安装（小分区设备）：payload 由 `installer/build.sh` 经随包 7-Zip（`installer/tools/7z/7z.exe`，Windows 7 x64 可运行）预打包成单个压缩包（`payload/z39blob.zip`，含 tmpl 版本为 `z39blob_tmpl.zip`，约 141KB）并推送至 `/etc_rw/z39blob.zip`，推送经 `/tmp` 中转 + 落地后 `md5sum` 校验（防止 jffs2 写满截断却报成功）。`/etc_rw` 只保留 blob 与少量软链接（`z39webd`、Web 外挂、控制台均不在 jffs2 落盘）；开机钩子/安装启动脚本把 blob 解压到 tmpfs `/tmp/z39unpack`，并在 `/tmp/z39web/{js,subpg,tmpl}` 建立原版 Web 子目录镜像（含 `z39ext` 链接），`index.html` 也由原版副本在 tmpfs 中加 hook 标签生成（`/etc_rw/etc_ro/web/index.html` 为符号链接）；`z39webd` 从 `/tmp/z39unpack/bin/z39webd -s /tmp/z39unpack/web/console` 运行，约 384KB 的 `/mnt/userdata` 也能装下。
- 自动更新（OTA）：`z39webd` 定时/手动读取仓库 `version` 文件（默认 `https://raw.githubusercontent.com/punguin-32k/zx297520_39_web/Build/version`；`version` 首行为版本号，后续行可放 `ota.sh` 链接：裸 `http(s)://...` 或 `ota=` / `url=` / `link=` 前缀均可）。当远端版本高于当前版本且存在更新链接时，下载更新脚本到 `/etc_rw/ota.sh` 并以独立子进程运行（`sh /etc_rw/ota.sh <新版本> <当前版本> <version_url> [repo_base]`），由脚本下载发布包（按已安装 blob 是否含 `web/hook/tmpl/` 选择 `z39blob_tmpl.zip` 或 `z39blob.zip` 资产，缺失时回退到安装器 zip 内的 `payload/<同名>`；jffs2 安装模式用 `z39webd.armv7` 资产；发布基地址缺省为 GitHub Releases）并替换文件、停止并用原参数重启 `z39webd`，因此守护进程不会覆盖自己正在运行的二进制。下载优先调用设备上的 `wget`/`curl`（支持 https）；没有下载器时使用内置明文 HTTP/1.0 客户端（含 UDP DNS 解析，仅支持 `http://`），此时访问 https 更新源会失败并报 `https_requires_wget`。可选配置 `/etc_rw/z39_update.conf`（`url=` 覆盖版本文件地址；`repo=` 传给 ota.sh 的发布下载基地址；`auto=1|0` 默认 `1` 开启后台自动检查；`delay=` 启动后首次检查延迟秒数，默认 `60`；`interval=` 自动检查间隔秒数，默认 `21600`）；状态文件 `/tmp/z39_update.state`、脚本输出 `/tmp/z39_ota.log` 与 `/tmp/z39_ota.result`。控制台「关于」页显示「设备更新」状态与「检查更新」按钮；`z39webd --fetch <url> <file>` 供 ota.sh 在无 wget 设备上下载；安装器卸载时同时清理 `/etc_rw/ota.sh`、`/etc_rw/z39_update.conf` 与 `/tmp/z39_update.*`。

- 安装器安装后会立即挂载并启动 z39webd，校验 39 端口 `/auth/status`、控制台首页及 80 端口原版 Web 的 `hook.js` 注入；卸载时取消 default_parameter_user 与 Web 的 bind 挂载、停止 z39webd、从 `/etc_rw/z39_bak` 恢复原 `path_sh`/`path_ro` 并 `nv save`，删除 `/etc_rw/{sbin,etc_ro,orig_web,z39_bak}` 与 `/etc_rw/z39blob.zip`，squashfs 原始文件不变。

#### 可选：离线解包重打包（将文件真正写入 squashfs 镜像）

如需离线修改固件镜像（不依赖 NV 重定向），可在电脑上解包 rootfs 镜像，把 `z39webd` 与 Web 文件加入后重新打包、刷回（建议使用 root/sudo 保持权限与属主，先备份原固件；以下路径以 rootfs 根为基准）：

1. **解包 rootfs 镜像**（从固件包取出或从设备 rootfs 分区备份的 squashfs 镜像）：

   ```sh
   unsquashfs -s rootfs.squashfs          # 查看原镜像压缩算法 / 块大小等参数，重打包时保持一致
   sudo unsquashfs -d squashfs-root rootfs.squashfs
   ```

2. **加入设备端程序**：

   ```sh
   sudo install -D -m 755 build/z39webd squashfs-root/usr/bin/z39webd
   ```

3. **开机自启**：与 jffs2 设备一致，原厂 `/etc/rc` 会执行 `sh /sbin/rm_dev.sh`，在该脚本末尾追加：

   ```sh
   # z39webd: 39-port API helper for the z39ext web hook
   if [ -x /usr/bin/z39webd ]; then
       (sh -c 'trap "" HUP; /usr/bin/z39webd -s /etc_ro/z39_web >/tmp/z39webd.log 2>&1 </dev/null &')
   fi
   ```

   szxf SDK 设备（`nv get zcgmi` 返回 `SZXF`，如 F231）把启动行改为 `/usr/bin/z39webd -s /etc_ro/z39_web -o szxf >/tmp/z39webd.log 2>&1 </dev/null &`；REMO/UFI SDK 设备改为 `/usr/bin/z39webd -s /etc_ro/z39_web -o remo >/tmp/z39webd.log 2>&1 </dev/null &`；确认 `squashfs-root/sbin/rm_dev.sh` 权限仍为 `755`。若目标固件没有 `/sbin/rm_dev.sh`，可把同一段追加到 `/etc/rc` 或对应开机脚本末尾（需自行确认该脚本被启动流程调用）。

4. **添加 Web 文件（两种方式，可任选其一或同时使用）**：

   - **侵入式（原版 Web 外挂 `web/hook/`，写入原版 Web 目录）**：把 z39ext 扩展挂进原版 `/etc_ro/web`，通过原版 80 端口页面使用扩展菜单：

     ```sh
     python3 web/hook/install_hook.py squashfs-root/etc_ro/web
     ```

     等价于复制 `web/hook/js/z39ext` → `squashfs-root/etc_ro/web/js/z39ext`、`web/hook/subpg/z39ext` → `squashfs-root/etc_ro/web/subpg/z39ext`，并在原版 `index.html` 的 `</body>` 前注入 `<script src="js/z39ext/hook.js"></script>`（其余原版文件不改动，脚本可重复执行，已注入则跳过；文件权限保持 `644`、目录 `755`）。

   - **39 式（独立 39 控制台 `web/console/`，不改原版 Web）**：把独立控制台放到 `/etc_ro/z39_web`，浏览器访问 `http://<设备IP>:39/`（登录后使用），原版 `/etc_ro/web` 保持不变：

     ```sh
     sudo mkdir -p squashfs-root/etc_ro/z39_web
     sudo cp -a web/console/. squashfs-root/etc_ro/z39_web/
     ```

     即 `index.html`、`favicon.svg`、`css/style.css`、`js/app.js`、`assets/head_cyan.png`（保持 `web/console/` 目录结构；`z39webd` 默认静态根即 `/etc_ro/z39_web`，上面的启动行已带 `-s /etc_ro/z39_web`）。

   - 两种方式可同时放入（即与安装器在 jffs2 设备上的默认安装结果一致）；只放 39 控制台时不改动原版 Web；只放侵入式外挂时不建 `/etc_ro/z39_web` 也可用（39 根路径返回 `not_found`，`/…` API 接口正常）。

5. **重新打包并刷回**：

   ```sh
   # 压缩算法与块大小按 unsquashfs -s 的结果调整（例如原镜像为 xz / 128K）
   sudo mksquashfs squashfs-root rootfs.new.squashfs -comp xz -b 128K -noappend
   ```

   用固件刷写工具或写入对应 rootfs 分区（确保新镜像不超过分区大小）；开机后验证：

   ```sh
   adb shell 'ps | grep z39webd; ls -l /usr/bin/z39webd /etc_ro/web/js/z39ext /etc_ro/z39_web; cat /tmp/z39webd.log'
   ```

## 原版 Web 外挂（web/hook/）

`web/hook/` 用于把本项目的 ZTE Web 改造部分（模组设置、频段锁定、小区锁定、命令调试、网卡配置，以及 szxf / REMO DM 可用的远控配置）从原版 Web 中分离出来：原版 ZTE Web（`/etc_ro/web`）原有 HTML/JS/CSS/i18n 文件全部保持原样，仅新增 `js/z39ext/`、`subpg/z39ext/`（标准 ZTE Web）与 `tmpl/z39ext/`（REMO/UFI Web）目录（对应仓库内 `web/hook/js/z39ext/`、`web/hook/subpg/z39ext/`、`web/hook/tmpl/z39ext/`），并在 `index.html` 的 `</body>` 前加入一行 `<script src="js/z39ext/hook.js"></script>`。

```sh
python web/hook/install_hook.py <原版 web 根目录>
```

- `hook.js` 在运行时向 RequireJS 路由表（标准 ZTE Web：`ext/menu` / `ext/menu_pppoe`；REMO/UFI Web：`config/ufi/menu`）追加 5 条基础路由，并在包含高级设置侧栏（标准 ZTE Web 为含 `#filter_main` 链接的侧栏；REMO/UFI Web 为含 `#sleep_mode` 与 `#others` 的「高级设置」侧栏，父级 `#device_setting`）的原版页面上自动插入「模组设置 / 频段锁定 / 小区锁定 / 命令调试 / 网卡配置」菜单项；启动时异步探测 `GET :39/optimize/status`，当返回 `remote:"szxf"`（兼容旧后端 `profile:"szxf"`）、`remote:"remo"`、`remote:"qrzl"` 或 `remote:"alk"` 时再动态追加第 6 条路由 `#remote_config` 与「远控配置」菜单项（菜单顺序保持在「网卡配置」之后）；若 REMO 模式下 `/optimize/status` 返回 `fota:true`，再动态追加 `#fota_config` 路由、`z39ext/fota_config` 页面与「升级控制」菜单项并插在「远控配置」之前（旧后端无 `fota` 字段时回退探测 `GET :39/fota/status` 的 `available`）。
- 7 个功能页（5 个基础页 + 升级控制页 + 远控配置页）由页面模板 + `js/z39ext/*.js`（AMD 匿名模块）提供，API 请求发往同一主机的 `:39` 端口（`z39webd`，与 goahead 共用登录态；CORS 头已内置）。标准 ZTE Web 使用 `subpg/z39ext/*.html`（客户端视图渲染）；REMO/UFI Web 由 `router.js` 按 `text!tmpl/<path>.html` + 模块 `init()` 加载，因此使用 `tmpl/z39ext/*.html`（`<div id="innerContainer">` 片段，侧栏 `ul[data-z39ext-remo="1"]` 由 `hook.js` 自动补全/高亮，`data-trans` 文案沿用 `$.i18n.prop` 覆盖，界面样式与原版 REMO 高级设置页一致）。
- 路由 hash：`#baseband_setting`、`#band_lock`、`#cell_lock`、`#cmd_debug`、`#nic_config`、`#remote_config`（`/optimize/status` 返回 `profile`/`remote` 为 `szxf`、`remo`、`qrzl` 或 `alk` 时注册，即 `-o szxf` / `-o remo` / `-o qrzl` / `-o alk`）。频段锁定使用新 hash `#band_lock`，原版 `#network_info`（网络信息）页面及其链接保持原样可用。
- `hook.js` 通过覆盖 `$.i18n.prop` 注入大量新增/改值翻译（中英文，含 6 个页面的文案与原 `copyright` / 卡选择文案覆盖），切换语言后依然生效；并保留原版 `com.js` JSON 解析异常时返回 `errorType:"Unknown"` 的兼容行为。
- 未修改原版 `index.html`、`js/main.js`、`js/ext/menu*.js`、`js/com.js`、`subpg/*.html`、`i18n/*.properties` 等任何基础内容（仅 `index.html` 增加一行外挂脚本标签）。
- **多 SDK 适配**：szxf SDK 以 `nv get zcgmi` 返回 `SZXF` 识别（不绑定具体机型），`z39webd -o szxf` 把原版频段选择 / IMEI 设置 / TTL 设置的 NV 开关置 0。`hook.js` 在所有 SDK 上都会隐藏原版 OTA/FOTA、USSD、DDNS 侧栏项（z39ext 工具页与原版高级设置侧栏均隐藏，对应功能由扩展页提供）；检测原版路由表是否含 `#band_selection`（szxf/F231 SDK）时还会隐藏原版 Web 上与 z39ext 重复的功能入口——`#frmAtCmd`（AT 命令框，无 NV 开关）、`.setImei`（IMEI 设置）、`.setTTLForm`（TTL 设置）、「基带调试」标题及各页面侧栏指向 `#band_selection` 的「频段选择」链接（原版多数页面未绑定 NV 开关）。`z39webd` 读取模组 SN 采用 NV 优先、AT 回退（REMO 的 SN 取 NV `remo_board_sn`，如 18 位 `JJ0505042960405103`；标准设备回退 `AT+BOARDNUM?`，如 `XF251402003292`），页面 SN 输入框长度与校验放宽为 14~32 位字母数字（`[0-9A-Za-z]{14,32}`）。

**REMO / UFI SDK**（如 R1869X，squashfs）：原版 Web 为 UFI/REMO 风格（RequireJS 配置在 `js/main.js`，菜单在 `js/config/ufi/menu.js`，页面模板在 `tmpl/*.html`，侧栏为模板内 `.nav_right`）。`hook.js` 检测到路由表含 `#device_setting` 后改用 REMO 路由（父级 `#device_setting`），在「高级设置」侧栏追加 z39ext 项并隐藏原版 `升级(#ota_update)` / `USSD(#ussd)` / `DDNS(#ddns)` 菜单项，页面模板使用 `tmpl/z39ext/*.html`（同样不含这三项）；`z39webd` 内置 AT 通道（SysV 消息队列直连 farps，无需 `/bin/gsmtty`），AT / 频段 / 小区 / 调试 / 网卡接口全部可用；模组 SN 优先读取 NV `remo_board_sn`，MAC 优先读取 NV（`wifi_mac` 等）；REMO 的 `AT+MAC?` 返回 `FFFFFFFFFFFF` 时 `read_mac` 回退读取 NV `wifi_mac`/`lan_mac`。REMO 写入时 SN 写 nvro item 60（`AT+MSN=` 同项）并同步 `remo_board_sn`/`remo_sn`，Wi-Fi/LAN MAC 写 `AT+MAC=`/`AT+MAC2=`、NV `wifi_mac`/`m_wifi_mac` 及 `/etc_rw/wifimac` 两行文件（补齐缺失的第二行可避免 ssv6x5x 驱动回退到 `00:33:33:33:33:33`），IMEI 写 nvro item 0 并同步 NV `imei`，重启后由 `zte_ufi`/驱动重新加载生效。远控配置页在 REMO/UFI Web 上以 `-o remo` 启动时出现（安装器在 REMO/UFI SDK 设备上自动附加 `-o remo`）：`hook.js` 探测到 `/optimize/status` 返回 `profile:"remo"`/`remote:"remo"` 后追加「远控配置」路由/菜单；全部 `tmpl/z39ext/*.html` 侧栏均静态包含 `#fota_config`（升级控制，位于前）与 `#remote_config` 项（当前页带 `class="active"`，非 REMO 或未检测到对应程序时由 `hook.js` 隐藏），避免动态插入造成侧栏晃动，页面将“服务器地址”标签改为“服务器路径”，并在状态下方显示“运行日志”行（`/proc` 快照：进程 cmdline/status/wchan/线程与 `/proc/sysvipc/msg` 队列信息），未运行显示绿色、运行中显示红色，说明文字包含三代键行为与外连风险提示；独立控制台的「远控配置」标签页同样显示，两套页面均按 `mode:"remo"` 显示“DM 服务可用（早期/中期/晚期 REMO-X）”、`gen` 与进程/队列信息。页面主标题为“DM连接配置”（szxf 仍为“远控配置”，侧边栏保持“远控配置”）；检测到 MQTT 客户端时在同一页面追加“MQTT连接配置”小节（客户端状态/运行状态/启用开关/服务器/端口/用户名/密码/上报间隔/首帧与循环上报表/运行日志），检测到二次认证客户端（`xinxun_auth`）时追加“二次认证配置”小节（客户端状态/运行状态/认证拦截状态/启用开关/服务器域名/服务器路径/认证白名单/运行日志），未命中时隐藏；页面仅在各程序运行中显示对应的运行日志行，未运行（stopped）时自动隐藏。hook.js 还会隐藏 xinxun 系列原厂模板侧栏中多余的 `<a data-trans="band_info" href="#lock_band">频段设置</a>`（存在于 adm_lan / adm_others / firewall / wifi_sleep_mode / ota_update / lock_band 等模板）：从菜单路由表原地移除 `#lock_band`、拦截 `#lock_band` 哈希与点击、隐藏所有对应链接（由 z39ext「频段锁定」页面替代）；各页面帮助文案已精简为分段/分点排版（hook 页向 `.notes-content li` 注入 `white-space: pre-line`，控制台 `.form-note > div` 使用 `pre-line`）。

**QRZL SDK**（MZ805 / MZ804 / DL801 / DZ801 等，NV 含 `qrzl_*` 键）：`hook.js` 探测到 `/optimize/status` 返回 `remote:"qrzl"` 后追加「远控配置」路由/菜单，页面标题为“QRZL云控配置”；程序状态显示 `云控程序可用：qrzl_app（普通） / qrzl_vsim（云卡） <路径>（<qrzl_version>）`（未找到时显示“未找到 QRZL 云控程序（qrzl_app / qrzl_vsim）”），隐藏服务器域名/地址/端口三行，按 `/remote/status` 的 `caps` 动态显示并保存：云控协议（`NONE`/`MQTT`/`HTTP`/`XUNYOU_MQTT`/`XLX`/`HMM_MQTT`/`QC_HTTP_POST`/`CS_HTTP`）、上报类型（`QICHENG`/`XUNJI`/`MY`/`LD`/`JIULING`/`XINPU`/`XUNYOU`）、HTTP 请求地址、请求间隔、CS 结果上报地址、MQTT 类型（`MQTT_TYPE_1`/`KY`/`XUNYOU`）/服务器/用户名/密码、云卡平台服务器/端口（仅云卡 qrzl_vsim 变体）、二次认证开关、断开用户网络、频段自动切换、上下行限速、OTA 检测地址；保存仅提交当前 `caps` 命中的字段，写入 NV + `nv save` 并重启 qrzl_app/qrzl_vsim；说明文字提示固定设备控制地址与云控风险；MQTT/二次认证小节仅在 REMO 模式显示。

**ALK SDK**（MZ803 v2.1 / V3.0-YT-135、LKS-L007 等，`zcgmi=ALK` 或 `iccid_check` 存在）：安装器在 `zcgmi=ALK` 或探测到 `iccid_check`（`/bin`、`/sbin`、`/usr/bin`、`/usr/sbin`、`/mnt/oem/bin`、`/mnt/userdata/bin`）时将 SDK 显示为 `ZX297520 ALK SDK` 并自动附加 `-o alk`（不再误判为 REMO/UFI SDK）；`hook.js` 探测到 `/optimize/status` 返回 `remote:"alk"` 后追加「远控配置」路由/菜单，页面标题为“ALK云控配置”；程序状态显示 `云控程序可用：iccid_check（NV 配置 / 硬编码） <路径>`（未找到时显示“未找到 ALK 云控程序（iccid_check）”），隐藏服务器域名/地址/端口三行，按 `/remote/status` 的 `variant` 与 `caps` 动态显示：NV 配置型显示服务器域名（`serverhost`）、服务器端口（`serverport`）、TCP 端口（`servertport`，模板键）与接口路径 path1..path9（仅存在的键显示），保存仅提交 `caps` 命中的字段；硬编码型显示只读的“固定服务器地址”行（`hardcoded_url`，从 `iccid_check` 提取的 http(s) 地址），无其他可编辑字段；启用/禁用保存到 `/etc_rw/z39_alk.conf` 并重启 `iccid_check`；说明文字提示 5 秒开机查杀、NV/硬编码两种变种、`factory_flag`/`test_flag` 门控与云控风险。

**DEMO SDK**（`zcgmi=DEMO`，如 `WZ2_CN_XX_TH_P42U05_W_09_20230605`，squashfs + 标准 ZTE Web）：安装器未命中 szxf / QRZL / ALK / REMO 特征时显示 `ZX297520 DEMO SDK`，不附加 `-o` 参数；`z39webd` 以空 profile 启动（`/optimize/status` 返回 `profile:""`、`remote:""`、`fota:false`），`hook.js` 按标准 ZTE Web 路由注册 5 个基础扩展页（模组设置 / 频段锁定 / 小区锁定 / 命令调试 / 网卡配置），不出现「远控配置」/「升级控制」入口（控制台隐藏对应标签）；安装流程与其他 squashfs 设备一致（`/etc_rw` 重定向 + `default_parameter_user` 固化）。该固件的 farps AT 协议为请求 `0x152e` / 应答 `0x1530`（MZ805 / UZ901 等为 `0x152d` / `0x152f`），`daemon/at.c` 首次请求自动探测并缓存，无需配置；实测 `AT+CGMI`/`AT+CGSN`/`AT+BOARDNUM?`/`AT+MAC?` 等正常（`ATI` 被固件限制返回 `+CME ERROR: 6003`），模组设置（SN `202306160011079`、IMEI、Wi-Fi/LAN MAC）、频段锁定、小区锁定、命令调试与 TTL 均可用。

## Windows 安装器（installer/）

`installer/` 是一个面向 Windows 7+（.NET Framework 3.5，CLR v2）的 WinForms 小工具 `Z39WebInstaller.exe`，界面采用与 39 登录页一致的深青主题（左侧品牌区 + 右侧固定设备信息字段与唯一日志框），安装过程在后台线程执行、日志随每一步实时滚动输出，结束后无论成功/失败均弹窗提示（成功时询问是否立即用默认浏览器打开 39 控制台页面 `http://<设备IP>:39/`，失败时显示原因并提示查看日志）；检测设备时读取 `/proc/cpuinfo` 校验目标必须为 ARMv7 且 Hardware 含 `ZX297520`（如 `TSP ZX297520V3`），不匹配则拒绝连接与安装；对 SquashFS 设备执行重复安装检查，仅当发现固件已内置/固化 z39webd 时判定为重复安装：连接后在状态栏提示「已固化（固件内置）」/警告，点击安装弹出「无法重复安装」对话框并拒绝，提示用户刷回原始版本后再安装（`/etc_rw` 重定向安装/残留允许正常重装并自动清理重建）；设备选择弹窗及主界面右上角提供「连接到无线adb设备」入口，无已连接设备时会扫描本机网关 5555，多个端口同时开放时弹出「选择无线 ADB 设备」窗口让用户选择。GUI 启动时首先弹出「公告」模态窗口：顶部以红框红字加粗突出重要提示（不会修改或自动开启远控等功能，显示已启用系固件或商家/第三方预装），下方依次展示免责声明（仅安装扩展文件及必要启动/挂载配置，不修改远控/升级/二次认证等既有参数或开关状态；安装后若看到远控状态为已启用系固件本身或商家/第三方预装所致，只有用户在网页中主动操作才会改变；第三方开源项目与中兴及运营商无关、风险自担等）与 GNU AGPL-3.0 开源协议声明，底部复选框「我已阅读并接受以上内容」未勾选前「确认」按钮禁用，勾选后方可确认进入主界面，关闭弹窗/按 Esc 则退出；公告支持轻量 Markdown 子集（`**加粗**`、`__下划线__`、`!!红字!!`，可嵌套，兼容 `<u>` / `<red>`）并仅少量使用于关键表述；命令行模式不显示该弹窗；每次启动时日志框会输出版权与 GNU AGPL-3.0 许可证声明，右侧功能顶栏右上角提供「关于」按钮（弹出版本号、完整许可证声明、开源协议与协议文档地址链接，发布包随附 `LICENSE` 文件）。版本号来自根目录 `version` 文件（`build.sh` 生成 `src/BuildInfo.g.cs`；安装器启动时异步拉取仓库远端 `version` 比对，若有新版本在左侧显示「发现新版本 vX.Y.Z」并写入日志，同时当前旧版本直接拒绝安装——点击「安装 Web 扩展」弹出「需要更新」提示并可一键打开 GitHub Releases 页面，命令行 `--auto-install` 同样拒绝并以 `RESULT=FAIL` 退出；即使仓库尚未发布 Releases 也强制要求前往 `https://github.com/punguin-32k/zx297520_39_web/releases` 下载。卸载 / 恢复不受影响）。通过自带的 `adb.exe`（不入库）把 `web/hook/` 与 `z39webd` 安装到可写 jffs2 rootfs 的设备：

- 「连接设备」：枚举 `adb devices` 中处于 `device` 状态的设备，逐台执行 `nv get imei` 获取设备标识符（不直接采用 adb 序列号作为标识）；仅 1 台设备时自动选中并记录日志「仅检测到 1 台设备，自动选择: IMEI · 序列号」，多台时弹出单选框对话框「当前已连接x台设备，请选择需要连接的设备」（选项显示 `IMEI · adb 序列号`）。后续所有 adb 命令（shell/push/pull/forward）均带 `-s <所选序列号>`（单台设备同样带 `-s`）；读取 `cr_version`、`nv get zcgmi`（`SZXF` 即 szxf SDK）、`/proc/mounts` 判定 rootfs 类型、`/etc_ro/web` 与 `#band_selection` 菜单识别 SDK，并填充设备信息字段；支持 jffs2 / ubifs / squashfs 三种 rootfs（squashfs 使用 NV 重定向方式安装，见「部署运行 → squashfs rootfs」）；其他未知 rootfs 类型 rootfs 字段标红并禁用「安装 Web 扩展」按钮；
- 「安装 Web 扩展」：点击后弹出确认框「是否确认安装zte_39_web(vX.Y.Z)?」（版本取自根目录 `version`；若更新检查发现新版本则直接拒绝并提示前往 GitHub Releases）。确认后日志实时逐行输出安装步骤（开始安装、备份、逐文件推送、重启与接口校验、恢复只读），不会等安装结束才一次性显示；执行内容：`mount -o remount,rw /` → 备份 `/etc_ro/web/index.html` 与 `/sbin/rm_dev.sh` 到 `/mnt/userdata/z39_bak/` → 推送 `/usr/bin/z39webd`（755）、`js/z39ext/*`、`subpg/z39ext/*` → `index.html` 注入 hook → 清理旧版安装器遗留的 `/sbin/terminal_mgmt` 包装脚本（设备自带 `/bin/terminal_mgmt` 不安装、不替换）→ `/sbin/rm_dev.sh`（原版 `/etc/rc` 会 `sh /sbin/rm_dev.sh`，改它比改 `/etc/rc` 安全，出问题最多 z39webd 不自启）追加 z39webd 自启段并 `chmod 755 /sbin/rm_dev.sh`（adb push 会覆盖执行位）→ 推送独立控制台 `web/console/*` 到 `/etc_ro/z39_web/`（「ZX297520 控制台」，浏览器直接访问 `http://<设备>:39/`）→ 以 `z39webd -s /etc_ro/z39_web` 启动（szxf SDK 即 `zcgmi=SZXF` 自动附加 `-o szxf` 启用运行时 Web 优化与 szxf 远控配置；REMO/UFI SDK 自动附加 `-o remo` 启用 REMO DM 远控配置；QRZL SDK 即 NV 含 `qrzl_*` 键、SDK 显示 `ZX297520 QRZL SDK` 自动附加 `-o qrzl` 启用 QRZL 云控配置；ALK SDK 即 `zcgmi=ALK` 或存在 `iccid_check`（六个路径），SDK 显示 `ZX297520 ALK SDK` 自动附加 `-o alk` 启用 ALK 云控配置；未命中任何 SDK 时 SDK 显示 `ZX297520 DEMO SDK`）→ 通过 `adb forward` 校验 39 端口 `/auth/status` 与控制台首页 → 恢复 `remount,ro`；
- 「卸载 / 恢复」：杀掉 z39webd 与 terminal_mgmt，删除推送文件（含旧版 `/sbin/terminal_mgmt`、`/etc_ro/z39_web` 控制台与 `/tmp/terminal_mgmt.*`）并用备份还原 `index.html`、`/sbin/rm_dev.sh`。
- 命令行模式：`Z39WebInstaller.exe --help | --auto-detect | --auto-install | --auto-uninstall`（`--help` / `-h` 输出用法、版本与许可证声明；所有命令行模式都会在 `installer.log` 开头写入版权与 GNU AGPL-3.0 许可证声明并同时输出到控制台；结果 `RESULT=OK/FAIL`，退出码 0/1；多设备时仍使用第一台设备，建议用 GUI 选择）。`--auto-install` 安装前会同步检查远端 `version`，发现新版本时直接拒绝安装并记录 GitHub Releases 地址（`RESULT=FAIL`）；squashfs 设备自动改用 NV path_sh/path_ro 重定向方式安装；其他未知 rootfs 类型直接拒绝安装（不改动设备）。

构建：先在仓库根执行 `./build.sh` 生成 `build/z39webd`（`-Os` + 段回收 + strip，约 79KB），再 `cd installer && ./build.sh`（读取根目录 `version` 生成 `src/BuildInfo.g.cs`，.NET SDK，`TargetFramework=net35`，自动从 PATH 中的 platform-tools 或 `ADB_SRC` 复制 `adb.exe`、`AdbWinApi.dll`、`AdbWinUsbApi.dll` 到 `dist/adb/`，这些文件不提交仓库；用随包的 `tools/7z/7z.exe` 生成 `payload/z39blob.zip` / `z39blob_tmpl.zip`，并把 `7z.exe`/`7z.dll` 复制到 `dist/` 作为运行时兜底打包工具——若 `payload/z39blob*.zip` 缺失，安装器会用 7z 现场打包，不再依赖 .NET 10 的 `blobtool`；构建机装有 `terser` 或设置 `TERSER` 时额外对 payload 内 JS 做仅去注释/空白的格式化压缩，可再省约 11KB）；发布目录 `installer/dist/` 包含 `LICENSE`（从仓库根目录复制）与 `payload/`（布局为 `bin/z39webd`、`web/hook/{js,subpg}/z39ext/*`、`web/console/*`，详见 `installer/README.md`）。当前版本支持 jffs2（可 `remount,rw`）、UBIFS（尚未真机实测）与 squashfs（经 NV `path_sh`/`path_ro` 重定向安装，见「部署运行 → squashfs rootfs」）设备。

## 鉴权

复用设备原厂 goahead 写入 NV 的登录状态，不校验 Cookie：

- `loginfo == "ok"` 且 `user_ip_addr == 客户端 IP` 且会话未超过 600 秒：`user_login_timemark` 兼容两种时钟基准——epoch 秒按 `sys_time()` 比较、uptime 秒按 `/proc/uptime` 比较（DEMO SDK 原厂 goahead 的 `SET_LGOIN_TIME`（页面 `bodyclick()`）会把该值写成 uptime 秒）；判定改为对两个时钟逐一代入校验（epoch 差值 ≤ 600 秒即有效；否则检查是否满足 uptime 窗口 `tm ≤ up+5 且 up-tm ≤ 600`），不再用时间戳大小阈值（`tm >= 1e9`）猜时钟基准，从而避免未 SNTP 同步的 1987/2000 年 epoch 值被误判成 uptime 导致永远未登录；普通受保护接口通过 `auth_ok` 校验成功时会把 `user_login_timemark` 刷新为当前时间（保持原时钟基准，运行时 NV，不 `nv save`），实现与 ZTE goahead 一致的 600 秒滑动空闲超时；`GET /auth/status` 使用不续期的 `auth_peek`，因此控制台每秒轮询不会延长会话；
- 或 `data_card == "1"`。

否则返回 `{"result":"failure","error":"not_login"}`。可通过原厂 Web 登录接口（`/reqproc/proc_post`，`goformId=LOGIN`）登录，
也可直接调用 39 端口的 `POST /auth/login`（独立控制台使用该接口）：校验通过后写入同一组 NV 登录字段，会话空闲 600 秒过期。
响应带 `Access-Control-Allow-Origin: *`。

登录失败记次与原厂 goahead（`zte_mgmt_login` / `zte_mgmt_login_fail`）一致，并复用同一组运行时 NV 键（不 `nv save`）：

- `psw_fail_num_str`：剩余尝试次数，默认/登录成功后为 5，每次密码错误减 1（最低 0）；`last_login_time`：最近一次实际校验密码的尝试时间（锁定期间的尝试不更新）；
- 剩余次数为 0 后锁定 300 秒：锁定期间即使密码正确也返回 `account_locked` 与剩余秒数，不校验密码；锁定到期后的下一次尝试自动将 `psw_fail_num_str` 复位为 5，登录成功同样复位为 5；
- 因与 39 端口共用同一组 NV 键，39 控制台与原厂 80 端口 Web 共享失败次数与锁定状态。

## HTTP API

所有响应为 JSON；失败格式 `{"result":"failure","error":"<code>"}`。

| 接口 | 参数 | 说明 / 返回 |
|---|---|---|
| `GET /auth/status` | — | 无需登录；被动检查登录态（不刷新 `user_login_timemark`）；`{"result":"success","login":true/false,"timeout":600,"attempts_left":5,"locked":false,"lock_remaining":0,"psw_fail_num_str":"5","login_lock_time":"-1","version":"1.0.3","project":"...","banner":"zx297520_39_webd By punguin-32k"}`：`attempts_left`/`psw_fail_num_str` 为剩余尝试次数（0-5），`locked` 为当前是否处于 5 次失败后的 300 秒锁定，`lock_remaining` 为锁定剩余秒数（未锁定为 0），`login_lock_time` 为原厂语义（距 `last_login_time` 300 秒内的剩余秒数，否则 `"-1"`） |
| `POST /auth/login` | `password=<管理密码>` | 校验 NV `admin_Password` 并写入 goahead 登录态（`loginfo=ok`/`user_ip_addr`/`user_login_timemark`，并把 `psw_fail_num_str` 复位为 5）；成功 `{"result":"success","login":true,"timeout":600,"attempts_left":5}`；密码错误 `{"result":"failure","error":"invalid_password","locked":false,"attempts_left":4,"lock_remaining":0}`（第 5 次错误 `locked:true`,`attempts_left:0`,`lock_remaining:300`）；锁定期间 `{"result":"failure","error":"account_locked","locked":true,"attempts_left":0,"lock_remaining":N}`；其他错误 `missing_password` / `write_failed` |
| `POST /auth/logout` | — | 清除登录态并返回 `{"result":"success"}` |
| `GET /optimize/status` | — | 无需登录；返回当前 `-o/--optimize` 生效的 profile 与远控/升级能力：`{"result":"success","profile":"szxf","remote":"szxf","fota":false}`（`profile` 为 `"szxf"` / `"remo"` / `"qrzl"` / `"alk"` / `""`；`remote` 为 `"szxf"`（`-o szxf`）、`"remo"`（`-o remo`）、`"qrzl"`（`-o qrzl`）、`"alk"`（`-o alk`）或 `""`（未带对应 profile）；`fota` 仅在 `-o remo*` 且检测到 REMO FOTA 服务时为 true；两套前端的“远控配置”入口在 `profile`/`remote` 为 `szxf`/`remo`/`qrzl`/`alk` 时显示，“升级控制”入口在 `fota` 为 true 时显示在“远控配置”前方） |
| `GET /update/status` | 需登录 | 返回自动更新状态：`{"result":"success","current":"1.0.3","latest":"1.0.4","link":"...","state":"idle\|checking\|up_to_date\|no_link\|started\|done\|failed","message":"","ota_result":"","url":"...","client":"/bin/wget\|builtin-http","auto":true,"interval":21600,"delay":60,"log":"..."}`；`latest`/`link` 取自远端 `version` 文件，`message` 为状态/失败原因（如 `updated`/`missing_update_link`/`https_requires_wget`），`log` 为 `/tmp/z39_ota.log` 末尾最多 1KB |
| `POST /update/check` | 需登录 | 立即触发一次更新检查（后台进程执行，不阻塞请求）：`{"result":"success","state":"checking"}`；已有检查/更新进行中返回 `busy`；触发失败返回 `trigger_failed`。发现新版本且存在更新链接时会下载 `/etc_rw/ota.sh` 并执行 |
| `GET /remote/status` | 需登录；需以 `-o szxf` / `-o remo`（含 `remo-a/b/c`） / `-o qrzl` / `-o alk` 启动 | 返回远控配置与运行状态，`mode` 为 `szxf`、`remo`、`qrzl` 或 `alk`，REMO 额外返回 `gen`（`a`/`b`/`c`）与 `mqtt`（是否检测到 MQTT 客户端，true/false）。szxf：`{"result":"success","mode":"szxf","available":true,"enabled":false,"server_name":"ww.zidianmao.cn","uri_field":"/wifi/xin_feng_wei_ye/statusUpdate","server_port":"80","state":"stopped","pid":0,"ps":"","log":""}`；`available` 表示 `/bin/terminal_mgmt` 是否存在，`enabled` 取 NV `terminal_mgmt_enable`（`"1"` 为 true），`server_name`/`uri_field`/`server_port` 取 NV `TM_SERVER_NAME`/`URI_FIELD`/`TM_SERVER_PORT`；`state` 为 `stopped`/`starting`（启动中：进程存在或启动时间戳在 3 秒内）/`running`；`pid` 与 `ps` 由 `ps` 探测 `/bin/terminal_mgmt` 得到；`log` 为 `/tmp/terminal_mgmt.log` 末尾最多 4KB 输出。REMO：`{"result":"success","mode":"remo","gen":"a","available":true,"enabled":true,"server_name":"1.2.3.4","uri_field":"/Flow/flow_callback?","server_port":"39","state":"running","pid":575,"ps":"  575 admin 0:06 zte_ufi 0 0","log":""}`；`available` 表示存在宿主程序（`zte_ufi`/`zte_mifi`/`zte_cpe`/`zte_dm`）或外部 `remo_dm_main`（晚期无内置 DM 引擎的变体如 MZ32W mqtt 仅当外部 `remo_dm_main` 存在时为 true，`enabled`/`state` 相应为 false/stopped）；`enabled` 按代际取有效状态（见上）；三个地址字段取 NV `remo_dm_request_host`/`remo_dm_request_path`/`remo_dm_request_port`；`state` 为 `stopped`/`running`（外部 `remo_dm_main` 进程存在，或宿主二进制含内置 DM 引擎且 `/proc/sysvipc/msg` 中存在对应代际队列 5468/5469；不再仅凭宿主进程存活判断，也无 `starting`），`pid`/`ps` 为对应宿主进程信息，`log` 为 REMO 的 /proc 运行日志快照（首行 `[remo] gen=... queue_key=... queue=present|absent pid=...`，随后为 `/proc/<pid>/cmdline`、`status` 关键字段、`wchan`、`task/*/comm` 线程列表及 `/proc/sysvipc/msg` 对应队列行；无进程/无队列时也会输出对应状态）。QRZL：`{"result":"success","mode":"qrzl","available":true,"enabled":false,"state":"stopped","pid":0,"ps":"","variant":"app","client":"/mnt/oem/bin/qrzl_app","version":"v1.1_20250917","caps":{...},"cfg":{...},"log":"..."}`：`available` 表示是否探测到 `qrzl_app`/`qrzl_vsim`（`variant` 为 `app`（普通）/`vsim`（云卡），`client` 为命中的程序路径，`version` 取 NV `qrzl_version`），`enabled` 取 `/etc_rw/z39_qrzl.conf`（文件不存在时等于程序是否运行），`state`/`pid`/`ps` 由 `ps` 探测 `qrzl_app`/`qrzl_vsim` 得到，`caps` 为字段能力标记（`proto`/`http_type`/`http_path`/`http_interval`/`http_cs`/`mqtt_type`/`mqtt_srv`/`vsim`/`auth`/`disconn`/`limit`/`band`/`ota_url`，取 NV 模板键存在性与二进制引用字符串的并集；`proto` 为真时 `http_*`/`mqtt_*` 整组为真，`vsim` 仅在探测到云卡程序或其二进制引用 `vsim_cloud_ip` 时为真），`cfg` 为全部 QRZL 相关 NV 当前值（`protocol_type`/`http_request_type`/`http_path`/`request_interval`/`http_cs_result_path`/`mqtt_type`/`mqtt_server`/`mqtt_username`/`mqtt_password`/`vsim_cloud_ip`/`vsim_cloud_port`/`authentic_switch`/`user_net_disconnect`/`lte_band_auto_switch`/`limit_down_speed`/`limit_up_speed`/`ota_check_url`），`log` 为 /proc 运行日志快照（首行 `[qrzl] prog=... variant=app|vsim enabled=-1|0|1 pid=...`，运行中附 cmdline/status/wchan/线程/fd 及 QRZL 相关 NV，未运行时显示 `(not running)`）。ALK：`{"result":"success","mode":"alk","available":true,"enabled":false,"state":"stopped","pid":0,"ps":"","variant":"nv","client":"/bin/iccid_check","hardcoded_url":"","caps":{"serverhost":true,"serverport":true,"servertport":true,"serverpath1":true,"serverpath2":true,"serverpath3":true,"serverpath4":true,"serverpath5":false,"serverpath6":false,"serverpath7":false,"serverpath8":false,"serverpath9":false},"cfg":{"serverhost":"dmp.momi-iot.com","serverport":"80","servertport":"6666","serverpath1":"/iotHub/api/device/v1/config/findConfig",...},"log":"..."}`：`available` 表示是否探测到 `iccid_check`（探测路径 `/bin`、`/sbin`、`/usr/bin`、`/usr/sbin`、`/mnt/oem/bin`、`/mnt/userdata/bin`），`variant` 为 `nv`（NV 配置型）或 `hardcoded`（硬编码型，`hardcoded_url` 为从二进制提取的固定服务器地址，NV 配置型为空字符串），`client` 为命中的程序路径，`caps` 为 `serverhost`/`serverport`/`servertport`/`serverpath1`..`serverpath9` 字段能力（以 ro NV 命名空间中实际存在的 `alk_serverhost`/`alk_serverport`/`alk_servertport`/`alk_serverpath1..9` 键为准，NV 服务不可达时回退为二进制引用字符串），`cfg` 为对应 NV 当前值（键名去掉 `alk_` 前缀），`enabled` 取 `/etc_rw/z39_alk.conf`（文件不存在时跟随进程运行状态），`state`/`pid`/`ps` 由 `ps` 探测 `iccid_check` 得到，`log` 为 /proc 运行日志快照（首行 `[alk] prog=... variant=nv|hardcoded enabled=-1|0|1 pid=...`，随后为进程 cmdline/status/wchan/线程/fd、ro NV 的 `alk_*` 值与 `factory_flag`/`test_flag`）。无可用后端返回 `not_supported` |
| `POST /remote/set` | 需登录；需以 `-o szxf` / `-o remo`（含 `remo-a/b/c`） / `-o qrzl` / `-o alk` 启动；szxf/REMO：`enabled=0/1`、`server_name`、`uri_field`、`server_port`；QRZL：`enabled=0/1` 加任意若干 QRZL 参数（未提交的字段保持原值）；ALK：`enabled=0/1` 加任意若干 `serverhost`、`serverport`、`servertport`、`serverpath1`..`serverpath9`（未提交的字段保持原值） | szxf：依次 `nv set` 写入 `terminal_mgmt_enable`、`TM_SERVER_NAME`、`URI_FIELD`、`TM_SERVER_PORT`，随后立即生效（`enabled=1` 若已有进程先停止再通过 pty supervisor 启动新进程，`enabled=0` 停止进程）；`server_name`（≤128）/`uri_field`（≤160）不得含空格。REMO 按代际写入并 `nv save`，重启设备后生效：A（早期）写 `remo_dm_switch=1/0`、`remo_dm_main_enable=0/1`（启用 0 / 禁用 1）；B（中期）写 `remo_dm_switch=1/0`、`remo_dm_main_enable=0`；C（晚期）写 `remo_dm_switch=1/0`、`remo_dm_main_enable`（启用时仅当 `/etc/rc` 含外部启动项且 `remo_dm_main` 存在写 1，否则 0；禁用时若 `/etc/rc` 无外部启动项则写 1 跳过内置 DM 线程，否则写 0）、`remo_dm_disable=0/1`（启用 0 / 禁用 1），三项地址均非空时写 `zte_wifi_pwd=MD5("xinxun"+host+"xinxun"+path+"xinxun"+port+"566")` 大写十六进制，并把 switch/host/path/port 镜像到 `/etc_rw/func_nv/`；三代均写 `remo_dm_request_host`、`remo_dm_request_path`、`remo_dm_request_port`；`server_name`/`uri_field` 可为空或上限 127 字节且不得含空格，`server_port` 可为空（写入空值）或 1-65535 数字。szxf 三项均必填：`server_name` ≤128 / `uri_field` ≤160 / `server_port` 为 1-65535 数字。QRZL：参数为 `protocol_type`、`http_request_type`、`http_path`、`request_interval`、`http_cs_result_path`、`mqtt_type`、`mqtt_server`、`mqtt_username`、`mqtt_password`、`vsim_cloud_ip`、`vsim_cloud_port`、`authentic_switch`、`user_net_disconnect`、`lte_band_auto_switch`、`limit_down_speed`、`limit_up_speed`、`ota_check_url`，仅当对应能力命中时才写入 NV（其余忽略，不触碰 `jh_*` 等其他组件），校验：协议 `protocol_type` 为 `""`/`NONE`/`HTTP`/`MQTT`/`XUNYOU_MQTT`/`XLX`/`HMM_MQTT`/`QC_HTTP_POST`/`CS_HTTP`，上报类型 `http_request_type` 为 `""`/`QICHENG`/`XUNJI`/`MY`/`LD`/`JIULING`/`XINPU`/`XUNYOU`，MQTT 类型为 `""`/`MQTT_TYPE_1`/`KY`/`XUNYOU`（枚举外仅允许与当前 NV 值相同），HTTP 路径/CS 路径/OTA 地址为可见 ASCII 且无空格 ≤255、MQTT 服务器/用户名/密码 ≤127、云卡服务器 ≤63（以上均可留空写入空值），`request_interval` 与限速为 1-9 位数字，`vsim_cloud_port` 为 1-65535，开关为 `0`/`1`（或当前 NV 值）；随后 `nv save`、写 `/etc_rw/z39_qrzl.conf`（`enabled=1/0`）、结束现有 `qrzl_app`/`qrzl_vsim` 进程并在启用时重新拉起；开机后 `enabled=0` 延时 15 秒查杀原厂启动的进程，`enabled=1` 延时 8 秒检查并拉起。成功 `{"result":"success"}`；错误 `invalid_enabled`/`invalid_server_name`/`invalid_uri`/`invalid_port`/`invalid_protocol_type`/`invalid_http_request_type`/`invalid_http_path`/`invalid_request_interval`/`invalid_http_cs_result_path`/`invalid_mqtt_type`/`invalid_mqtt_server`/`invalid_mqtt_username`/`invalid_mqtt_password`/`invalid_vsim_ip`/`invalid_switch`/`invalid_speed`/`invalid_ota_url`/`write_failed`/`not_supported`。ALK：参数 `serverhost`、`serverport`、`servertport`、`serverpath1`..`serverpath9` 对应 ro NV 键 `alk_serverhost`、`alk_serverport`、`alk_servertport`、`alk_serverpath1..9`，仅当能力命中（键存在于 ro NV）时才通过 NV 服务消息队列（key 4134，op 1 set / op 6 commit）直接写入 ro 命名空间并提交（与 `/bin/nv set` 的 cfg 命名空间相互独立）；硬编码型无服务器键，仅保存开关；`enabled=0` 立即结束 `iccid_check`，`enabled=1` 结束旧进程后重新拉起，并写 `/etc_rw/z39_alk.conf`（`enabled=1/0`）；开机后 `enabled=0` 延时 5 秒查杀原厂 `/etc/rc` 启动的进程，`enabled=1` 且未运行则延时 8 秒拉起。校验：`serverhost` 为空或 ≤63 位字母/数字/`.`/`-`/`_`（`invalid_server_host`），`serverport`/`servertport` 为空或 1-65535 数字（`invalid_port`），路径为空或以 `/` 开头且 ≤63 位可见 ASCII、无空格（`invalid_server_path`）。成功 `{"result":"success"}`；错误 `invalid_enabled`/`invalid_server_host`/`invalid_server_path`/`invalid_port`/`write_failed`/`not_supported` |
| `GET /remote/mqtt/status` | 需登录；需以 `-o remo`（含 `remo-a/b/c`）启动 | 返回 REMO MQTT 配置与运行状态；未检测到 MQTT 客户端时返回 `{"result":"success","available":false}`。命中时返回 `{"result":"success","available":true,"enabled":true,"client":"/bin/remo_mqtt_dev","state":"running","pid":806,"ps":"...","host":"8.155.50.137","port":"1883","username":"xinxun","password":"123456","report_time":"300","table_first":"1,2,...,45","table_loop":"1,2,...,45","log":"..."}`：`enabled` 取 `/etc_rw/z39_mqtt.conf`（缺省为 true），`client` 为探测到的客户端路径，`state`/`pid`/`ps` 由 `ps` 探测 MQTT 客户端进程得到，配置字段取 NV `remo_mqtt_request_host`/`port`/`username`/`password`、`remo_mqtt_report_time`、`remo_mqtt_table_first`/`loop`，`log` 为 /proc 运行日志快照（首行 `[mqtt] client=... enabled=... pid=... port=...`，随后为进程 cmdline/status/wchan/线程/fd、匹配配置端口的 `/proc/net/tcp`/`tcp6` 行及 `/dev/logcat_printf` 设备） |
| `POST /remote/mqtt/set` | 需登录；需以 `-o remo`（含 `remo-a/b/c`）启动且检测到 MQTT 客户端；`enabled=0/1`、`server_name`、`server_port`、`username`、`password`、`report_time`、`table_first`、`table_loop` | 写入 NV `remo_mqtt_request_host`/`port`/`username`/`password`、`remo_mqtt_report_time`、`remo_mqtt_table_first`/`loop` 并 `nv save`，同时写 `/etc_rw/z39_mqtt.conf`（`enabled=1/0`）；随后结束并（启用时）重新拉起 MQTT 客户端使配置立即生效，禁用时只结束进程并在开机后阻止其运行。校验：`server_name` 1-63 字节、`server_port` 1-65535、`username` 1-63 字节、`password` 1-255 字节（以上均为可见 ASCII 且不含空白）、`report_time` 10-29999999、`table_first`/`table_loop` 为 1-45 的逗号分隔数字且 ≤127 字节。不写 `remo_mqtt_enable`/`remo_mqtt_dev_enable`（避免 `/etc/rc` 检查 `/mnt/userdata/bin` 缺失后复位并重启）。成功 `{"result":"success"}`；错误 `invalid_enabled`/`invalid_server_name`/`invalid_port`/`invalid_username`/`invalid_password`/`invalid_report_time`/`invalid_table`/`write_failed`/`not_supported` |
| `GET /remote/auth/status` | 需登录；需以 `-o remo`（含 `remo-a/b/c`）启动 | 返回 REMO 二次认证配置与运行状态；未检测到客户端时返回 `{"result":"success","available":false}`。命中时返回 `{"result":"success","available":true,"enabled":true,"client":"/bin/xinxun_auth","state":"running","pid":1284,"ps":"...","host":"ww.zidianmao.cn","path":"/index/index/getTokenIccid?","whitelist":"","whitelist_key":"auth_whitelist2","slot":"2","local_switch":"0","log":"..."}`：`enabled` 取 NV `xinxun_auth_switch`（非 `"0"` 即 true），`client` 为探测到的客户端路径，`state`/`pid`/`ps` 由 `ps` 探测 `xinxun_auth` 进程得到，`host`/`path` 取 `auth_custom_host`/`auth_custom_path`，`whitelist` 取当前卡槽键 `auth_whitelist<slot>`，`slot` 取 `remo_uicc_sim`（缺失/非法回退 1），`local_switch` 取 NV `auth_local_switch`（`"1"` 表示认证拦截生效），`log` 为 /proc 运行日志快照（首行 `[auth] client=... enabled=... switch=... local_switch=... slot=... whitelist_key=... pid=...`，随后为进程 cmdline/status/wchan/线程/fd、认证相关 NV 状态与当前 MAC DROP 规则） |
| `POST /remote/auth/set` | 需登录；需以 `-o remo`（含 `remo-a/b/c`）启动且检测到二次认证客户端；`enabled=0/1`、`server_name`、`uri_field`、`whitelist` | 写入 NV `xinxun_auth_switch`（启用 1 / 禁用 0）、`auth_custom_host`、`auth_custom_path`、`auth_whitelist<remo_uicc_sim>`，并写 `auth_local_switch=0`、执行 `nv save`；随后结束 `xinxun_auth` 进程、删除其插入的 MAC DROP 规则（FORWARD / mangle PREROUTING 中 `mac-source` 且 `DROP` 的规则），启用时再重新拉起客户端使配置立即生效。校验：`server_name` 为 1-127 字节可见 ASCII 且不含空白与 `/`；`uri_field` 为 1-127 字节可见 ASCII、不含空白且以 `/` 开头；`whitelist` 为空或分号分隔的 17 位 MAC（`AA-BB-CC-DD-EE-FF` / `AA:BB:CC:DD:EE:FF`，同一 MAC 内分隔符一致），总长 ≤799 字节。不写 `xinxun_auth_enable`/`xinxun_auth_zk_enable`。成功 `{"result":"success"}`；错误 `invalid_enabled`/`invalid_server_name`/`invalid_uri`/`invalid_whitelist`/`write_failed`/`not_supported` |
| `GET /fota/status` | 需登录；需以 `-o remo`（含 `remo-a/b/c`）启动 | 返回 REMO FOTA 配置与运行状态；未检测到 FOTA 服务时返回 `{"result":"success","available":false}`。命中时返回 `{"result":"success","available":true,"client":"/bin/guanghetong_ftse","state":"running","pid":844,"ps":"  844 admin      0:00 guanghetong_ftse","host":"fota.china-m2m.com","port":"80","auto_update":"1","interval_day":"15","allow_roaming":"0","current_state":"idle","new_version_state":"no_new_version","version":"MZ32WCA_CN14_XDMPTZ_ZXDF_P42U28_W_177_20260109","log":"..."}`：`client` 为探测到的程序路径，`state`/`pid`/`ps` 由 `ps` 探测 FOTA 进程得到（`running`/`stopped`），`host`/`port` 取 `fota_request_host`/`fota_request_port`，`auto_update`/`interval_day`/`allow_roaming` 取 `fota_updateMode`/`fota_updateIntervalDay`/`fota_allowRoamingUpdate`，`current_state`/`new_version_state` 取 `fota_current_upgrade_state`/`fota_new_version_state`，`version` 取 `cr_inner_version`，`log` 为 /proc 运行日志快照（首行 `[fota] client=... pid=...`，随后为进程 cmdline/status/wchan/线程/fd、FOTA 相关 NV 快照与 `/proc/sysvipc/msg` 的 5463 队列行） |
| `POST /fota/set` | 需登录；需以 `-o remo`（含 `remo-a/b/c`）启动且检测到 FOTA 服务；`server_name`、`server_port`、`auto_update`、`interval_day`、`allow_roaming` | 写入 NV `fota_request_host`、`fota_request_port`、`fota_updateMode`、`fota_updateIntervalDay`、`fota_allowRoamingUpdate` 并 `nv save`；不结束/重启 FOTA 进程（避免 `zte_mifi` 60 秒进程监控触发重启），修改服务器/端口后需重启设备生效。校验：`server_name` 为 1-127 字节可见 ASCII 且不含空白与 `/`；`server_port` 为 1-65535；`auto_update`/`allow_roaming` 为 `0`/`1`；`interval_day` 为 1-365 的整数（最多 3 位）。不写 `remo_fota_se_enable`/`fota_dm_enable`/`remo_fota_watchdog_enable`。成功 `{"result":"success"}`；错误 `invalid_server_name`/`invalid_port`/`invalid_auto_update`/`invalid_interval_day`/`invalid_allow_roaming`/`write_failed`/`not_supported` |
| `GET /ttl/status` | 需登录 | 返回当前 TTL `{"result":"success","ttl":64}`（依次取 `/etc_rw/z39web_ttl`、NV `ttl_value`、`/proc/sys/net/ipv4/ip_default_ttl`） |
| `POST /ttl/set` | 需登录；`ttl=<1-255>` | 写 NV `ttl_value` 并持久化到 `/etc_rw/z39web_ttl`，立即设置 `ip_default_ttl` 与 `iptables mangle` TTL 规则（br0→ttl，wan1/eth0/wlan0-vxd→ttl+1）；返回 `ttl`；错误 `invalid_ttl`/`write_failed` |
| `GET /adbd/status` | 需登录 | 返回 adbd 控制状态 `{"result":"success","adbd":true,"service_port":"5555","persist_port":"5555","tcp_enabled":true,"tcp_port":"5555"}`：`adbd` 为 adbd 进程是否运行；`service_port`/`persist_port` 为 NV `service.adb.tcp.port`/`persist.adb.tcp.port` 原值；`tcp_enabled`/`tcp_port` 为有效无线 ADB 状态与端口（优先 `persist.adb.tcp.port`，回退 `service.adb.tcp.port`，仅 1-65535 数字有效） |
| `POST /adbd/set` | 需登录；`adbd=0\|1`（可选，缺省保持当前运行状态）、`tcp=0\|1`（可选，缺省不改 NV）、`port=<1-65535>`（`tcp=1` 时必填，`tcp=0` 时忽略） | `tcp=1` 将 `service.adb.tcp.port` 与 `persist.adb.tcp.port` 写入端口并 `nv save`；`tcp=0` 将两者置空（端口置空）并 `nv save`；随后 `killall adbd`，`adbd=1` 时以子 shell `sh -c 'adbd &'` 后台启动（不阻塞守护进程）；返回 `changed` 及同 `/adbd/status` 字段（轮询等待 adbd 状态变化最多 1.5 秒）；错误 `invalid_adbd`/`invalid_tcp`/`invalid_port`/`write_failed` |
| `GET /baseband/status` | — | `{"result":"success","sn":"...","imei":"...","wifi_mac":"...","lan_mac":"..."}` |
| `POST /baseband/set_sn` | `sn=<14~32 位字母/数字>` | 标准设备写 `AT+BOARDNUM` + `nv set sn=...`；REMO 写 nvro item 60（≤20 字节）+ NV `remo_board_sn`/`remo_sn`；错误 `invalid_sn`/`write_failed` |
| `POST /baseband/set_imei` | `imei=<15 位数字>` | 写 `/dev/cpnv`（0x13/0/8/BCD，nvro item 0）并 flush，REMO 同步 NV `imei`；重启生效；`invalid_imei` |
| `POST /baseband/set_wifi_mac` | `wifi_mac=<12 位十六进制，可带冒号或连字符>` | `AT+MAC=...`；REMO 同步 NV `wifi_mac` 与 `/etc_rw/wifimac` 第一行；`invalid_wifi_mac` |
| `POST /baseband/set_lan_mac` | `lan_mac=<12 位十六进制，可带冒号或连字符>` | `AT+MAC2=...`；REMO 同步 NV `m_wifi_mac` 与 `/etc_rw/wifimac` 第二行；`invalid_lan_mac` |
| `GET /band/status` | — | `{"result":"success","support":"B1,...","locked":"B1,...","reside":"3,3"}`；若 `AT+ZLTEBAND?` 返回默认全频段掩码（B1-B66 共 20 个频段：B1,B2,B3,B4,B5,B7,B8,B12,B13,B17,B20,B25,B26,B28,B34,B38,B39,B40,B41,B66）则 `locked` 归一化为空字符串（视为未锁定） |
| `POST /band/set_lock` | `band_list=B1,B3,...` | `AT+ZLTEBAND=<9 位位图>` + 回读校验 + CFUN 复位；`invalid_band_list`/`write_failed` |
| `GET /cell/status` | — | `band`、`arfcn`、`pci`、`ci`、`cell_lock_set`、`cell_lock_state`、`network_type`、`cpin` |
| `POST /cell/set_lock` | `lc=0/1&arfcn=<1-6 位>&pci=<0-3 位可选>` | 解锁 `lc=0` 或锁定 `AT+ZLTELC=1,arfcn[,pci]`，回读校验后复位；`invalid_cell_lock`/`write_failed` |
| `GET /cell/neighbors` | `force=1` 可选 | 有缓存直接返回 `{"result":"success","cells":[...]}`；无缓存且未扫描返回 `cells:[],scanning:false`；扫描中 `cells:[],scanning:true,elapsed:N,avg:N`；`force=1` 清缓存并触发后台扫描 |
| `POST /debug/at` | `cmd=<以 AT 开头，≤60 字符>` | 通过内置 AT 通道（SysV 消息队列 → farps）发送 `<cmd>\r\n` 并回传原始 AT 应答，返回 `output`/`timeout`/`truncated`；`invalid_at_cmd`/`cmd_too_long` |
| `POST /debug/shell` | `cmd=<≤1024 字符>` | 运行 `/bin/sh -c <cmd>`，最长 15 秒、输出上限 8192 字节；`invalid_cmd`/`cmd_too_long` |
| `GET /nic/adb`、`GET /nic/mode` | — | `mode`(0 user/1 debug/2 factory/3 amt)、`mode_name`、`adb`、`adbd`、`custom`、`usb_enum_mode`、`functions`、`net_type`(rndis/ecm/mbim)、`net_nv`(NV `select_type` 原值)、`serial_num`、`acm_num` |
| `POST /nic/set_mode` | `mode=0..3` | 兼容接口；运行时切换（按 NV `select_type` 选网卡类型），不写 NV；`invalid_mode` |
| `POST /nic/set_adb` | `enable=1/0` | 兼容接口，等价于 `mode=1/0` |
| `POST /nic/apply` | `mode=0..3&net=rndis/ecm/mbim&adb=0/1&rndis=0/1&diag=0/1&serial=0/1&acm=0/1` | 模式 + 网卡类型 + 功能一起应用并写 NV `select_type` + 重枚举。`net` 可省（取当前网卡类型或 rndis）；网卡勾选时以 net 名作为 functions 首项（如 `mbim,diag,adb,serial`），至少选一项。返回 `changed/mode/mode_name/net/net_nv/functions`；错误 `invalid_mode`/`invalid_net`/`invalid_funcs` |
| `GET /loginpage/config` | — | 无需登录；返回登录页配置 `user`、`mate`、`hint1`、`hint2`、`theme`（`#RRGGBB`）、`stripes`（整面斜纹开关）、`has_avatar`、`has_bg` |
| `POST /loginpage/set` | 需登录；`user`、`mate`、`hint1`、`hint2`、`theme=#RRGGBB`、`stripes=0/1` | 保存登录页/主题配置到 `/etc_rw/z39web_login.conf`；错误 `invalid_user`/`invalid_mate`/`invalid_hint`/`invalid_theme`/`invalid_stripes`/`write_failed` |
| `POST /loginpage/reset` | 需登录 | 恢复默认配置（管理员/初音、默认提示、`#39C5BB`、显示斜纹）并删除自定义头像与登录页背景 |
| `POST /loginpage/avatar` | 需登录；请求体为 PNG/JPG 原始字节（≤200KB） | 校验文件头后保存为 `/etc_rw/z39web_avatar`；错误 `avatar_too_large`/`invalid_image`/`upload_failed` |
| `POST /loginpage/avatar/delete` | 需登录 | 删除自定义头像（登录页回退到内置默认头像） |
| `GET /loginpage/avatar` | — | 无需登录；返回已上传头像（`image/png` 或 `image/jpeg`，`Cache-Control: no-store`）；未上传返回 `not_found` |
| `POST /loginpage/bg` | 需登录；请求体为 PNG/JPG 原始字节（≤320KB） | 校验文件头后保存为 `/etc_rw/z39web_bg`（替代登录页左侧默认渐变背景，叠加斜纹与暗色遮罩）；错误 `bg_too_large`/`invalid_image`/`upload_failed` |
| `POST /loginpage/bg/delete` | 需登录 | 删除自定义登录页背景（回退到默认渐变背景） |
| `GET /loginpage/bg` | — | 无需登录；返回已上传登录页背景（`image/png` 或 `image/jpeg`，`Cache-Control: no-store`）；未上传返回 `not_found` |

静态文件：`GET`/`HEAD` 请求未匹配任何 API 路由时，会从静态根目录（默认 `/etc_ro/z39_web`，`-s/--s <dir>` 覆盖）读取并返回文件；`/` 映射到 `index.html`，目录或文件不存在时返回 `not_found`；拒绝包含 `..` 或反斜杠的路径。

### 关键行为说明

- **超时保护**：AT 请求默认 5 秒超时（`/debug/at` 10 秒，超时后回收消息队列并返回 `timeout:true`）；`/bin/nv`、`/bin/sh` 等外部命令捕获默认 5 秒超时（`/debug/shell` 15 秒），超时杀死子进程组并记录 `[z39webd] timeout:`，防止单线程服务阻塞。
- **频段/小区锁定**：写入后回读校验，再 `AT+CFUN=0` → 1 秒 → `AT+CFUN=1`，等待 `+CFUN: 1` 后恢复 `AT+ZEMSCI=1`。
- **邻区扫描**：`AT+ZSCISCAN=?` 只触发一次，随后每 2 秒轮询 `AT+ZNCELLINFO?`，最长 60 秒；成功结果原子写入 `/tmp/zte39_nb.json`，耗时平滑值存 `/tmp/zte39_nb.hist`。高频轮询/重复触发曾导致设备重启，故保持低频。
- **网卡模式**：0=user（`usb_enum_mode=1`、默认 PID 1557）、1=debug（0、0581）、2=factory（2、0534）、3=amt（3、0201）；写 `functions` 顺序 `<网卡>[,diag][,adb][,serial][,acm]`、`f_serial/instances_serial=2`、`f_acm/instances=1`、`idVendor=19d2`。含 `mbim` 时 `idProduct=ff00`、`bmAttributes=224`，否则 `bmAttributes=192`。含 `adb` 则确保 `adbd` 运行，否则 `killall adbd`。
- **网卡类型与 NV**：RNDIS→`select_type=select_rndis`，MBIM→`select_type=select_mbim`（重启保持）；ECM 无对应 NV 值（仅主机 `sysId!=0` 或 ro NV `forcenetcard_type=force_ecm` 时原厂才枚举 ECM），因此 ECM 仅当前运行生效，NV 写回 `select_rndis`，重启回到 RNDIS。NDIS 不提供（内核未注册 `f_ndis`）。
- **MBIM**：当前固件 `f_mbim` 控制通道在 Windows 下不可用（约 72 秒后设备报代码 43，详见 `docs/zx297520-usb-kernel.md` 10.5），仅作为实验选项保留。

## 参考与外部项目

本仓库不包含任何第三方项目的源代码或二进制。实现依据来自对自有设备原厂固件的本地逆向分析（仅为互操作目的）：

- 原厂 `goahead` Web 服务：登录态 NV 字段与 `loginfo` / `data_card` 判定逻辑；
- 原厂 `zte_ufi`：USB 模式枚举、`functions`/PID/`bmAttributes`、NV `select_type` / `forcenetcard_type` 规则；
- 原厂 `at_server` / `libatext`：`AT+ZLTEBAND`、`AT+ZLTELC`、`AT+ZEMSCIQ`、`AT+ZSCISCAN`、`AT+ZNCELLINFO`、`AT+BOARDNUM`、`AT+MAC`/`AT+MAC2` 等指令与应答格式。

以上原厂组件及其固件镜像均未随本仓库分发，相关名称与商标归其权利人所有。
构建使用开源 GNU Arm Embedded Toolchain（<https://developer.arm.com/downloads/-/gnu-rm>）。
若后续引入其它开源项目的代码，将在此注明出处并链接到对应仓库。

## 免责声明与许可

- 本项目为非官方工具，仅供学习研究与自有设备调试；修改 SN/IMEI/MAC、锁定频段/小区、切换 USB 模式可能导致设备无法联网或无法被系统识别，请自行评估风险并保留恢复手段（设备 Wi-Fi / 重启 / ADB）。
- 本项目采用 GNU Affero General Public License v3.0（AGPL-3.0-or-later）许可证，Copyright (C) punguin-32k 2010~2028，详见 [LICENSE](LICENSE)；联系方式：punguin2023@163.com。
- 所有源码文件头部均包含版权与 AGPL-3.0 许可证声明；编译产物 `z39webd` 每次启动及 `--help` / `--version` 均输出该声明，Windows 安装器每次启动在日志区输出声明并在「关于」对话框中提供协议全文链接，39 端口控制台「关于」页给出版权声明与开源协议文档地址。
