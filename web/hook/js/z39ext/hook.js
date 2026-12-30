/*
 * zx297520_39_web z39ext web hook - web extension for the stock ZTE web UI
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
(function () {
  "use strict";
  if (window.Z39EXT && window.Z39EXT.installed) { return; }
  var Z = window.Z39EXT = window.Z39EXT || {};
  Z.installed = true;

  /* z39ext - external hook for the stock ZTE web UI.
   * Adds the z39 tool pages (module/band/cell/debug/nic) on top of the
   * untouched stock web files. Only index.html gets one extra <script>. */

  Z.routes = [
    { hash: "#baseband_setting", path: "z39ext/baseband_setting", level: "3", parent: "#local_set", requireLogin: true, checkSIMStatus: false },
    { hash: "#band_lock", path: "z39ext/bandlock", level: "3", parent: "#local_set", requireLogin: true, checkSIMStatus: false },
    { hash: "#cell_lock", path: "z39ext/cell_lock", level: "3", parent: "#local_set", requireLogin: true, checkSIMStatus: false },
    { hash: "#cmd_debug", path: "z39ext/cmd_debug", level: "3", parent: "#local_set", requireLogin: true, checkSIMStatus: false },
    { hash: "#nic_config", path: "z39ext/nic_config", level: "3", parent: "#local_set", requireLogin: true, checkSIMStatus: false }
  ];

  /* REMO / UFI web UI (R1869X etc.) uses config/ufi/menu with a different
   * parent tree and tmpl/ pages; register the same pages under device_setting. */
  Z.remoRoutes = [
    { hash: "#baseband_setting", path: "z39ext/baseband_setting", level: "3", parent: "#device_setting", requireLogin: true, checkSIMStatus: false },
    { hash: "#band_lock", path: "z39ext/bandlock", level: "3", parent: "#device_setting", requireLogin: true, checkSIMStatus: false },
    { hash: "#cell_lock", path: "z39ext/cell_lock", level: "3", parent: "#device_setting", requireLogin: true, checkSIMStatus: false },
    { hash: "#cmd_debug", path: "z39ext/cmd_debug", level: "3", parent: "#device_setting", requireLogin: true, checkSIMStatus: false },
    { hash: "#nic_config", path: "z39ext/nic_config", level: "3", parent: "#device_setting", requireLogin: true, checkSIMStatus: false }
  ];
  Z.remo = false;

  Z.hasBandSelection = false;
  Z.optimizeProfile = "";
  Z.remoteMode = "";
  Z.remoteSupported = false;
  Z.remoteChecked = false;
  Z.fotaSupported = false;
  Z.fotaChecked = false;
  Z.menuItems = [
    { href: "#baseband_setting", key: "baseband_setting" },
    { href: "#band_lock", key: "band_lock" },
    { href: "#cell_lock", key: "cell_lock" },
    { href: "#cmd_debug", key: "cmd_debug" },
    { href: "#nic_config", key: "nic_config" }
  ];

  Z.i18n = {
    "zh-cn": {
  "copyright": "企鹅君Pungun &copy; 2010-2028 版权所有",
  "sim_select": "卡选择",
  "sim_type_RSIM_only": "外插卡",
  "sim_type_ESIM1_only": "内置一",
  "sim_type_ESIM2_only": "内置二",
  "sim_type_ESIM3_only": "内置三",
  "baseband_setting": "模组设置",
  "baseband_status": "状态",
  "baseband_sn": "SN",
  "baseband_wifi_mac": "无线MAC",
  "baseband_lan_mac": "有线MAC",
  "baseband_mac_invalid": "MAC地址必须为12位十六进制",
  "baseband_read": "读取",
  "baseband_save": "保存",
  "baseband_note": "修改 SN / IMEI / MAC 后需重启设备生效。\n• SN：14-32 位字母或数字；IMEI：15 位数字；MAC：12 位十六进制。",
  "baseband_loading": "正在读取...",
  "baseband_ttl": "TTL",
  "baseband_ttl_apply": "应用",
  "baseband_ttl_applied": "TTL 已设置为 ",
  "baseband_ttl_invalid": "TTL 必须为 1-255 的数字",
  "adbd_control": "adbd 控制",
  "adbd_status": "adbd 状态",
  "adbd_running": "运行中",
  "adbd_stopped": "未运行",
  "adbd_switch": "adbd 开关",
  "adbd_tcp": "无线ADB开关",
  "adbd_port": "无线ADB端口",
  "adbd_apply": "应用",
  "adbd_on": "开启",
  "adbd_off": "关闭",
  "adbd_applied": "设置已应用",
  "adbd_unchanged": "内容未修改",
  "adbd_port_invalid": "端口必须为 1-65535 的数字",
  "adbd_invalid": "开关参数无效",
  "adbd_fail": "操作失败",
  "adbd_note": "adbd 控制：关闭 adbd 会结束 adbd 进程；无线ADB关闭时将 service.adb.tcp.port 与 persist.adb.tcp.port 置空，端口输入框不可填写；应用后重启 adbd 使设置生效。",
  "remote_config": "远控配置",
  "remote_program_status": "程序状态",
  "remote_prog_ok": "远控程序可用，当前远控受到支持",
  "remote_prog_missing": "远控文件不存在",
  "remote_status": "运行状态",
  "remote_running": "运行中",
  "remote_starting": "启动中",
  "remote_stopped": "未运行",
  "remote_pid": "PID",
  "remote_log": "运行日志",
  "remote_log_empty": "暂无输出",
  "remote_enable": "是否启用远程控制程序",
  "remote_enabled_yes": "启用",
  "remote_enabled_no": "禁用",
  "remote_server_name": "服务器域名",
  "remote_uri_field": "服务器地址",
  "remote_server_port": "服务器端口",
  "remote_read": "刷新",
  "remote_save": "保存",
  "remote_loading": "正在读取...",
  "remote_read_ok": "读取成功",
  "remote_saving": "正在保存...",
  "remote_saved": "保存成功",
  "remote_invalid_port": "端口必须为 1-65535 的数字",
  "remote_invalid_name": "请输入服务器域名",
  "remote_invalid_uri": "请输入服务器地址",
  "remote_not_login": "登录状态失效，请重新登录",
  "remote_fail": "操作失败",
  "remote_not_supported": "当前设备不支持远控配置",
  "remote_prog_remo": "DM 服务可用",
  "remote_prog_remo_missing": "未找到 DM 服务程序，当前固件不支持 DM",
  "remote_gen_a": "早期 REMO-A",
  "remote_gen_b": "中期 REMO-B",
  "remote_gen_c": "晚期 REMO-C",
  "remote_server_path": "服务器路径",
  "remote_note": "保存后立即启动或停止远控程序，并写入设备配置；重启后仍按“是否启用”自动运行。\n\n• 启用：连接下方填写的远控服务器。\n• 禁用：立即停止远控程序。\n\n注意：连接外部服务器存在安全与隐私风险，服务方可能下发限速指令、远程命令，甚至获取位置信息（把随身 WiFi 变成定位器）。请仅使用可信服务器。",
  "remote_note_remo": "保存后写入设备配置并持久化，重启后生效。\n\n• 启用：设备按下方填写的服务器信息连接 DM 服务器。\n• 禁用：停止 DM 上报；晚期固件还会阻止其回退到内置服务器。\n• 服务器域名 / 路径 / 端口可留空，修改后请重启设备生效。\n\n注意：连接外部服务器存在安全与隐私风险，服务方可能下发限速指令、远程命令，甚至获取位置信息。请仅使用可信服务器。",
  "remote_dm_config": "DM连接配置",
  "remote_mqtt_config": "MQTT连接配置",
  "remote_mqtt_program_status": "客户端状态",
  "remote_mqtt_prog_ok": "MQTT 客户端可用",
  "remote_mqtt_prog_missing": "未找到 MQTT 客户端",
  "remote_mqtt_enable": "是否启用 MQTT 客户端",
  "remote_mqtt_host": "MQTT 服务器",
  "remote_mqtt_port": "MQTT 端口",
  "remote_mqtt_username": "用户名",
  "remote_mqtt_password": "密码",
  "remote_mqtt_report_time": "上报间隔（秒）",
  "remote_mqtt_table_first": "首帧上报表",
  "remote_mqtt_table_loop": "循环上报表",
  "remote_invalid_username": "请输入用户名",
  "remote_invalid_password": "请输入密码",
  "remote_invalid_report_time": "上报间隔必须为 10-29999999 之间的数字",
  "remote_invalid_table": "上报表必须为 1-45 的逗号分隔数字，最长 127 字符",
  "remote_note_mqtt": "保存后写入设备配置，并立即重启 MQTT 客户端（重启设备后仍保留）。\n\n• 启用：客户端连接下方填写的 MQTT 服务器并定期上报。\n• 禁用：立即停止客户端，开机后也不会运行。\n• 上报间隔单位为秒；上报表为 1-45 的编号，用英文逗号分隔。\n\n注意：MQTT 服务器可下发限速、短信、VPN、白名单、重启/关机、恢复出厂等远程指令，存在安全与隐私风险，请仅使用可信服务器。",
  "remote_auth_config": "二次认证配置",
  "remote_auth_program_status": "客户端状态",
  "remote_auth_prog_ok": "二次认证客户端可用",
  "remote_auth_prog_missing": "未找到二次认证客户端",
  "remote_auth_enable": "是否启用二次认证",
  "remote_auth_whitelist": "认证白名单",
  "remote_auth_enforce": "认证拦截状态",
  "remote_auth_enforce_on": "已开启（白名单外的终端会被拦截）",
  "remote_auth_enforce_off": "未开启（终端可正常上网）",
  "remote_invalid_whitelist": "白名单必须为空或以分号分隔的 MAC 地址（如 AA-BB-CC-DD-EE-FF）",
  "remote_note_auth": "保存后写入设备配置，并立即重启二次认证程序（重启设备后仍保留）。\n\n• 启用：未认证的终端需在认证页面完成短信认证后才能上网。\n• 禁用：立即停止认证程序，所有终端可正常上网。\n• 认证服务器地址为 http://服务器/路径；白名单填写可直接上网的 MAC 地址，多个地址用分号分隔（如 AA-BB-CC-DD-EE-FF）。\n\n注意：二次认证会连接外部服务器，并可能拦截未认证终端的网络访问，请谨慎配置。",
  "remote_qrzl_config": "QRZL云控配置",
  "remote_prog_qrzl_app": "qrzl_app（普通）",
  "remote_prog_qrzl_vsim": "qrzl_vsim（云卡）",
  "remote_prog_qrzl_ok": "云控程序可用",
  "remote_prog_qrzl_missing": "未找到 QRZL 云控程序（qrzl_app / qrzl_vsim）",
  "remote_qrzl_proto": "云控协议",
  "remote_qrzl_http_type": "上报类型",
  "remote_qrzl_http_path": "HTTP 请求地址",
  "remote_qrzl_interval": "请求间隔（秒）",
  "remote_qrzl_http_cs": "CS 结果上报地址",
  "remote_qrzl_mqtt_type": "MQTT 类型",
  "remote_qrzl_mqtt_server": "MQTT 服务器",
  "remote_qrzl_mqtt_user": "MQTT 用户名",
  "remote_qrzl_mqtt_pass": "MQTT 密码",
  "remote_qrzl_vsim_ip": "云卡平台服务器",
  "remote_qrzl_vsim_port": "云卡平台端口",
  "remote_qrzl_auth_switch": "二次认证开关",
  "remote_qrzl_net_disconnect": "断开用户网络",
  "remote_qrzl_band_auto": "频段自动切换",
  "remote_qrzl_limit_down": "下行限速（Kbps）",
  "remote_qrzl_limit_up": "上行限速（Kbps）",
  "remote_qrzl_ota_url": "OTA 检测地址",
  "remote_qrzl_unset": "未设置",
  "remote_qrzl_switch_off": "关闭",
  "remote_qrzl_switch_on": "开启",
  "remote_qrzl_proto_none": "禁用（NONE）",
  "remote_qrzl_invalid_enum": "选项值无效",
  "remote_qrzl_invalid_field": "输入内容无效（不能包含空格且不超过长度限制）",
  "remote_qrzl_invalid_interval": "请求间隔必须为数字",
  "remote_qrzl_invalid_switch": "开关值无效",
  "remote_qrzl_invalid_speed": "限速必须为数字",
  "remote_note_qrzl": "保存后写入 QRZL 云控程序（qrzl_app 普通 / qrzl_vsim 云卡）读取的 NV 并立即重启该程序；重启设备后仍按“是否启用”运行。\n\n• 是否启用：启用时启动 QRZL 云控程序；禁用时立即结束该程序，并在开机 15 秒后查杀原厂启动的进程（仅管控 qrzl_app / qrzl_vsim，不改动 jh_* 等其他组件）。\n• 字段为本机 QRZL 参数模板中的 qrzl_* NV 键与当前 qrzl_app/qrzl_vsim 二进制实际引用键的并集：云控协议（NONE / MQTT / HTTP / XUNYOU_MQTT / XLX / HMM_MQTT / QC_HTTP_POST / CS_HTTP）、上报类型（QICHENG / XUNJI / MY / LD / JIULING / XINPU / XUNYOU）、HTTP 地址 / 请求间隔 / CS 结果地址、MQTT 类型（MQTT_TYPE_1 / KY / XUNYOU）/ 服务器 / 用户名 / 密码、云卡平台服务器 / 端口、二次认证 / 断网 / 自动切频 / 限速 / OTA 检测地址。\n• 不同变种实现不同：MZ805 qrzl_app 只区分 空或 NONE（不启动业务云控线程）与其它值（启动新讯 MQTT 线程），不读取上报类型 / HTTP / MQTT 等键；DZ801/mz804-honyu 等 qrzl_app 按协议值选择 HTTP / MQTT / XLX / HMM_MQTT / QC_HTTP_POST / CS_HTTP 与上报类型；MZ804 qrzl_vsim 使用云卡平台服务器 / 端口。\n• 设备控制地址 devcontrol.szqrzl.com 固定写在程序中，无法通过 NV 修改；云控协议 NONE 仅关闭业务云控线程，设备控制线程仍会运行。\n\n注意：云控服务方可下发限速、断网、二次认证、OTA 升级或关机等指令，存在安全与隐私风险，请谨慎配置。",
  "remote_alk_config": "ALK云控配置",
  "remote_prog_alk_nv": "iccid_check（NV 配置）",
  "remote_prog_alk_hard": "iccid_check（硬编码）",
  "remote_prog_alk_missing": "未找到 ALK 云控程序（iccid_check）",
  "remote_alk_hardcoded": "固定服务器地址",
  "remote_alk_serverhost": "服务器域名",
  "remote_alk_serverport": "服务器端口",
  "remote_alk_servertport": "TCP 端口（模板键）",
  "remote_alk_path1": "配置接口路径（path1）",
  "remote_alk_path2": "状态接口路径（path2）",
  "remote_alk_path3": "信息上报路径（path3）",
  "remote_alk_path4": "流量上报路径（path4）",
  "remote_alk_path5": "扩展接口路径 5",
  "remote_alk_path6": "扩展接口路径 6",
  "remote_alk_path7": "扩展接口路径 7",
  "remote_alk_path8": "扩展接口路径 8",
  "remote_alk_path9": "扩展接口路径 9",
  "remote_alk_invalid_host": "服务器域名仅支持字母、数字、点、横线与下划线，最长 63 字符",
  "remote_alk_invalid_path": "接口路径必须以 / 开头，不能包含空格，最长 63 字符",
  "remote_note_alk": "保存后写入 ALK 云控程序（iccid_check）读取的 NV 并立即重启该程序；重启设备后仍按“是否启用”运行。\n\n• 是否启用：启用时启动 iccid_check；禁用时立即结束该程序，并在开机 5 秒后查杀原厂 /etc/rc 启动的进程（仅管控 iccid_check）。\n• NV 配置型（如 MZ803 v2.1）：读取 ro 分区键 alk_serverhost（服务器域名）、alk_serverport（HTTP 端口）、alk_servertport（模板保留 TCP 端口）、alk_serverpath1..9（接口路径；当前程序使用 1 配置获取 findConfig、2 设备状态 deviceState、3 设备信息上报 uploadDeviceInfo、4 流量上报 flowUpload）。保存时通过 NV 服务直接写入 ro 分区并提交。\n• 硬编码型（如 MZ803 V3.0-YT-135）：服务器地址与 Basic 认证信息写死在 iccid_check 中（上方显示从程序提取的固定地址），无法通过 NV 修改，仅支持启用 / 禁用。\n• 两种变种开机时都受 ro 键 factory_flag（不能为 0）与 test_flag（不能为 1）门控，本页不会修改这两个键。\n\n注意：ALK 云控服务方可下发 SIM 切卡、限速、WiFi 修改、强制重启 / 恢复出厂等指令（视变种而定），存在安全与隐私风险，请仅使用可信服务器。",
  "fota_config": "升级控制",
  "fota_prog_ok": "升级服务可用",
  "fota_prog_missing": "未找到升级服务程序",
  "fota_host": "升级服务器",
  "fota_port": "升级服务器端口",
  "fota_auto_update": "自动检测新版本",
  "fota_interval_day": "自动检测周期（天）",
  "fota_allow_roaming": "允许漫游时升级",
  "fota_version": "当前版本",
  "fota_invalid_auto": "自动检测设置无效",
  "fota_invalid_interval": "自动检测周期必须为 1-365 的数字",
  "fota_invalid_roaming": "漫游升级设置无效",
  "fota_not_supported": "当前设备不支持升级控制",
  "fota_note": "保存后写入设备配置；修改升级服务器或端口后需重启设备生效。\n• 自动检测：开启后设备定时检测新版本，关闭后不再自动检测；周期单位为天。\n• 允许漫游时升级：开启后漫游状态下也会检测和下载，可能产生漫游费用。\n\n注意：升级服务会连接服务器并下载安装程序，请仅使用可信服务器。",
  "fota_saved_reboot": "保存成功，修改升级服务器或端口后需重启设备生效",
  "baseband_read_ok": "读取成功",
  "baseband_saving": "正在保存...",
  "baseband_saved": "保存成功，请重启设备生效",
  "baseband_unchanged": "内容未修改",
  "baseband_sn_invalid": "SN必须为14-32位字母或数字",
  "baseband_imei_invalid": "IMEI必须为15位数字",
  "baseband_not_login": "登录状态失效，请重新登录",
  "baseband_fail": "操作失败",
  "baseband_rebooting": "正在重启设备...",
  "band_lock": "频段锁定",
  "band_current_reside": "当前使用频段",
  "band_current_lock": "已锁定频段",
  "band_select": "选择频段",
  "band_lock_button": "锁定选择",
  "band_lock_note": "锁定后稍等即可生效。",
  "band_lock_none": "未锁定",
  "band_read_failed": "获取频段信息失败",
  "band_invalid": "频段选择无效",
  "band_locking": "正在锁定...",
  "band_select_empty": "请至少选择一个频段",
  "band_lock_success": "频段锁定成功",
  "band_lock_fail": "频段锁定失败",
  "band_non_lte": "非LTE模式",
  "band_no_reside": "无有效驻留频段",
  "cell_lock": "小区锁定",
  "cell_current_arfcn": "当前驻留频点",
  "cell_current_pci": "当前驻留小区",
  "cell_current_band": "当前驻留频段",
  "cell_locked_arfcn": "已锁定频点",
  "cell_locked_pci": "已锁定小区",
  "cell_lock_state": "小区锁定状态",
  "cell_lock_arfcn": "锁定频点",
  "cell_lock_pci": "锁定小区",
  "cell_lock_enable": "是否锁定小区",
  "cell_lock_on": "锁定",
  "cell_lock_off": "解锁",
  "cell_locked": "已锁定",
  "cell_unlocked": "未锁定",
  "cell_lock_note": "锁定后稍等即可生效。",
  "cell_lock_submit": "提交",
  "cell_restore": "还原",
  "cell_restored": "已还原为当前设置",
  "cell_lock_arfcn_required": "锁定操作需要输入频点，小区ID可选",
  "cell_lock_pci_invalid": "请输入正确小区ID",
  "cell_lock_success": "小区锁定设置成功",
  "cell_lock_fail": "小区锁定设置失败",
  "cell_read_failed": "获取小区锁定信息失败",
  "cell_applying": "正在提交...",
  "cell_neighbors": "附近小区",
  "neighbor_band": "频段",
  "neighbor_arfcn": "频点",
  "neighbor_pci": "小区(PCI)",
  "neighbor_ci": "小区标识",
  "neighbor_rsrp": "信号(RSRP)",
  "neighbor_select": "选择",
  "neighbor_serving": "当前",
  "neighbor_none": "暂无附近小区信息",
  "neighbor_scanning": "正在搜索附近小区...",
  "neighbor_scanning_eta": "（预计还需约 {0} 秒）",
  "neighbor_scanning_elapsed": "（已用 {0} 秒）",
  "neighbor_idle": "点击“刷新”搜索附近小区",
  "neighbor_read_failed": "获取附近小区信息失败",
  "neighbor_selected": "已填入锁定频点与小区",
  "cell_neighbors_note": "点击“选择”可快速填入频点与小区，再点“提交”生效。\n附近小区搜索通常需要 1~2 分钟，可点“刷新”重新搜索。",
  "cmd_debug": "命令调试",
  "cmd_debug_mode": "执行方式",
  "cmd_debug_mode_at": "AT 命令",
  "cmd_debug_mode_shell": "Shell 命令",
  "cmd_debug_command": "命令",
  "cmd_debug_common": "常用命令",
  "cmd_debug_exclusive": "独占命令",
  "cmd_debug_output": "输出",
  "cmd_debug_exec": "执行",
  "cmd_debug_clear": "清空",
  "cmd_debug_empty_cmd": "请输入命令",
  "cmd_debug_invalid_at": "请输入以 AT 开头的命令",
  "cmd_debug_too_long": "命令过长",
  "cmd_debug_running": "正在执行...",
  "cmd_debug_done": "执行完成",
  "cmd_debug_fail": "执行失败",
  "cmd_debug_timeout": "执行超时，已终止",
  "cmd_debug_truncated": "输出过长，已截断",
  "cmd_debug_note_at": "AT 模式：向模组发送原始 AT 指令并显示应答。\n• 命令需以 AT 开头，最长 60 字符。\n• “常用命令”为常用 3GPP 指令，可在下拉框搜索；“独占命令”为 ZTE 扩展指令。",
  "cmd_debug_note_shell": "Shell 模式：通过设备 /bin/sh 执行命令。\n• 单次最长 15 秒，输出上限约 8KB。\n• 点击“清空”可清除显示内容。",
  "nic_config": "网卡配置",
  "nic_current_mode": "当前模式",
  "nic_mode": "模式",
  "nic_mode_debug": "调试模式（ADB 开启）",
  "nic_mode_user": "用户模式（仅网卡）",
  "nic_mode_factory": "仅 AT 模式（工厂）",
  "nic_mode_amt": "AMT 模式（危险）",
  "nic_mode_applying": "正在切换...",
  "nic_mode_ok": "切换成功",
  "nic_mode_fail": "切换失败",
  "nic_mode_timeout": "切换超时，请刷新页面确认状态",
  "nic_mode_usb_off": "已切换，USB 网卡与 ADB 已断开；可通过设备 WiFi 或重启设备恢复",
  "nic_switched_off": "已切换，USB 网卡与 ADB 已断开",
  "nic_read_failed": "获取网卡配置失败",
  "nic_apply": "提交",
  "nic_confirm_factory": "切换到仅 AT 模式后 USB 网卡与 ADB 会断开，当前 USB 网络将不可用（可通过设备 WiFi 或重启设备恢复）。是否继续？",
  "nic_confirm_amt": "AMT 模式有风险：切换后 USB 网卡与 ADB 会断开，可能无法通过当前连接返回（可通过设备 WiFi 或重启设备恢复）。是否继续？",
  "nic_config_note": "修改网卡模式或功能后会立即重新枚举 USB。\n• RNDIS：通用，Windows / Linux / macOS 均可用。\n• ECM：主要用于 Linux / macOS（Windows 需驱动）。\n• MBIM：当前固件在 Windows 下不可用。\n• RNDIS / MBIM 写入配置，重启后保持；ECM 仅当前生效，重启恢复 RNDIS。",
  "nic_funcs": "配置对应串口功能",
  "nic_func_adb": "ADB 调试",
  "nic_func_rndis": "网卡（RNDIS）",
  "nic_func_diag": "诊断口（DIAG）",
  "nic_func_serial": "串口（SERIAL）",
  "nic_func_acm": "ACM 串口",
  "nic_func_apply": "应用功能组合",
  "nic_func_invalid": "请至少选择一项功能",
  "nic_func_confirm_no_rndis": "未选择网卡功能，应用后 USB 网络将不可用（可通过 ADB 或重启恢复），是否继续？",
  "nic_func_confirm_no_adb": "未选择 ADB 调试，应用后将无法使用 ADB（可通过设备 WiFi 或重启恢复），是否继续？",
  "nic_func_confirm_no_net_no_adb": "未选择网卡功能与 ADB，应用后 USB 网络与 ADB 都将不可用（可通过设备 WiFi 或重启恢复），是否继续？",
  "nic_mode_custom": "（自定义）",
  "nic_net_type": "网卡类型",
  "nic_net_rndis": "RNDIS（Windows 通用）",
  "nic_net_ecm": "ECM（Linux/macOS）",
  "nic_net_mbim": "MBIM（Windows 不可用）",
  "nic_func_ecm": "网卡（ECM）",
  "nic_func_mbim": "网卡（MBIM）",
  "nic_net_invalid": "不支持的网卡类型",
  "nic_tip_net_off": "USB 网卡将关闭",
  "nic_tip_adb_off": "ADB 调试将关闭",
  "nic_tip_mbim": "当前固件 MBIM 可能不可用（Windows 下设备报代码 43）",
  "nic_tip_ecm_win": "ECM 在 Windows 下无驱动，USB 网卡将不可用",
  "nic_tip_sep": "；",
  "nic_net_timeout_lost": "已提交，但当前连接已断开，无法确认结果；可改用设备 Wi-Fi 访问或重新连接后刷新确认。"
},
    "en": {
  "copyright": "penguin &copy; 2010-2028 Corporation. All rights reserved",
  "sim_select": "SIM Card Selection",
  "sim_type_RSIM_only": "SIM",
  "sim_type_ESIM1_only": "ESIM1",
  "sim_type_ESIM2_only": "ESIM2",
  "sim_type_ESIM3_only": "ESIM3",
  "baseband_setting": "Baseband Settings",
  "baseband_status": "Status",
  "baseband_sn": "SN",
  "baseband_wifi_mac": "Wireless MAC",
  "baseband_lan_mac": "Wired MAC",
  "baseband_mac_invalid": "MAC must be 12 hex digits",
  "baseband_read": "Read",
  "baseband_save": "Save",
  "baseband_note": "Reboot is required after changing SN / IMEI / MAC.\n• SN: 14-32 letters or digits; IMEI: 15 digits; MAC: 12 hex digits.",
  "baseband_loading": "Reading...",
  "baseband_ttl": "TTL",
  "baseband_ttl_apply": "Apply",
  "baseband_ttl_applied": "TTL set to ",
  "baseband_ttl_invalid": "TTL must be a number between 1 and 255",
  "adbd_control": "adbd Control",
  "adbd_status": "adbd Status",
  "adbd_running": "Running",
  "adbd_stopped": "Not running",
  "adbd_switch": "adbd Switch",
  "adbd_tcp": "Wireless ADB Switch",
  "adbd_port": "Wireless ADB Port",
  "adbd_apply": "Apply",
  "adbd_on": "On",
  "adbd_off": "Off",
  "adbd_applied": "Settings applied",
  "adbd_unchanged": "No change",
  "adbd_port_invalid": "Port must be a number between 1 and 65535",
  "adbd_invalid": "Invalid switch value",
  "adbd_fail": "Operation failed",
  "adbd_note": "adbd control: turning adbd off stops the adbd process; turning wireless ADB off clears service.adb.tcp.port and persist.adb.tcp.port and disables the port field; applying restarts adbd.",
  "remote_config": "Remote control",
  "remote_program_status": "Program status",
  "remote_prog_ok": "Remote control program available, remote control is supported",
  "remote_prog_missing": "Remote control file not found",
  "remote_status": "Status",
  "remote_running": "Running",
  "remote_starting": "Starting",
  "remote_stopped": "Not running",
  "remote_pid": "PID",
  "remote_log": "Runtime log",
  "remote_log_empty": "No output yet",
  "remote_enable": "Enable remote control",
  "remote_enabled_yes": "Enabled",
  "remote_enabled_no": "Disabled",
  "remote_server_name": "Server domain",
  "remote_uri_field": "Server address",
  "remote_server_port": "Server port",
  "remote_read": "Refresh",
  "remote_save": "Save",
  "remote_loading": "Loading...",
  "remote_read_ok": "Loaded",
  "remote_saving": "Saving...",
  "remote_saved": "Saved",
  "remote_invalid_port": "Port must be a number between 1 and 65535",
  "remote_invalid_name": "Enter the server domain",
  "remote_invalid_uri": "Enter the server address",
  "remote_not_login": "Login expired, please log in again",
  "remote_fail": "Operation failed",
  "remote_not_supported": "Remote control is not supported on this device",
  "remote_prog_remo": "DM service available",
  "remote_prog_remo_missing": "DM service not found; this firmware does not support DM",
  "remote_gen_a": "early REMO-A",
  "remote_gen_b": "middle REMO-B",
  "remote_gen_c": "late REMO-C",
  "remote_server_path": "Server path",
  "remote_note": "Saved and the remote-control program starts/stops immediately; after reboot it follows the enable setting.\n\n• Enabled: connects to the remote-control server below.\n• Disabled: stops the remote-control program immediately.\n\nWarning: connecting to an external server carries security and privacy risks — the operator may send rate-limit or remote commands, or obtain location data (turning the MiFi into a tracker). Use trusted servers only.",
  "remote_note_remo": "Saved to the device and kept after reboot.\n\n• Enabled: the device connects to the DM server below.\n• Disabled: stops DM reporting; late firmware also blocks its built-in server fallback.\n• Server domain / path / port may be left empty; reboot after changing them.\n\nWarning: connecting to an external server carries security and privacy risks — the operator may send rate-limit or remote commands, or obtain location data. Use trusted servers only.",
  "remote_dm_config": "DM connection",
  "remote_mqtt_config": "MQTT connection",
  "remote_mqtt_program_status": "Client status",
  "remote_mqtt_prog_ok": "MQTT client available",
  "remote_mqtt_prog_missing": "MQTT client not found",
  "remote_mqtt_enable": "Enable MQTT client",
  "remote_mqtt_host": "MQTT server",
  "remote_mqtt_port": "MQTT port",
  "remote_mqtt_username": "Username",
  "remote_mqtt_password": "Password",
  "remote_mqtt_report_time": "Report interval (s)",
  "remote_mqtt_table_first": "First report table",
  "remote_mqtt_table_loop": "Loop report table",
  "remote_invalid_username": "Enter the username",
  "remote_invalid_password": "Enter the password",
  "remote_invalid_report_time": "Report interval must be a number between 10 and 29999999",
  "remote_invalid_table": "Report table must be comma-separated numbers 1-45, up to 127 characters",
  "remote_note_mqtt": "Saved to the device and the MQTT client restarts immediately (the settings persist after reboot).\n\n• Enabled: connects to the MQTT server below and reports periodically.\n• Disabled: stops the client immediately and keeps it stopped after boot.\n• Report interval is in seconds; report tables are IDs 1-45 separated by commas.\n\nWarning: the MQTT server can send rate-limit, SMS, VPN, whitelist, reboot/shutdown and factory-reset commands. Use trusted servers only.",
  "remote_auth_config": "Secondary authentication",
  "remote_auth_program_status": "Client status",
  "remote_auth_prog_ok": "Secondary authentication client available",
  "remote_auth_prog_missing": "Secondary authentication client not found",
  "remote_auth_enable": "Enable secondary authentication",
  "remote_auth_whitelist": "Whitelist",
  "remote_auth_enforce": "Enforcement",
  "remote_auth_enforce_on": "Active (non-whitelisted clients are blocked)",
  "remote_auth_enforce_off": "Inactive (clients can access the network)",
  "remote_invalid_whitelist": "Whitelist must be empty or semicolon-separated MAC addresses (e.g. AA-BB-CC-DD-EE-FF)",
  "remote_note_auth": "Saved to the device and the authentication program restarts immediately (the settings persist after reboot).\n\n• Enabled: unauthenticated clients must pass the SMS portal before getting internet access.\n• Disabled: stops the program immediately and all clients can access the network.\n• The auth server is http://<domain><path>; whitelist MACs go online directly, separated by semicolons (e.g. AA-BB-CC-DD-EE-FF).\n\nWarning: secondary authentication contacts an external server and may block unauthenticated clients. Configure with care.",
  "remote_qrzl_config": "QRZL cloud control",
  "remote_prog_qrzl_app": "qrzl_app (normal)",
  "remote_prog_qrzl_vsim": "qrzl_vsim (cloud SIM)",
  "remote_prog_qrzl_ok": "Cloud control program available",
  "remote_prog_qrzl_missing": "QRZL cloud control program not found (qrzl_app / qrzl_vsim)",
  "remote_qrzl_proto": "Cloud protocol",
  "remote_qrzl_http_type": "Report type",
  "remote_qrzl_http_path": "HTTP request URL",
  "remote_qrzl_interval": "Request interval (s)",
  "remote_qrzl_http_cs": "CS result URL",
  "remote_qrzl_mqtt_type": "MQTT type",
  "remote_qrzl_mqtt_server": "MQTT server",
  "remote_qrzl_mqtt_user": "MQTT username",
  "remote_qrzl_mqtt_pass": "MQTT password",
  "remote_qrzl_vsim_ip": "Cloud SIM server",
  "remote_qrzl_vsim_port": "Cloud SIM port",
  "remote_qrzl_auth_switch": "Secondary auth switch",
  "remote_qrzl_net_disconnect": "Disconnect client network",
  "remote_qrzl_band_auto": "Auto band switching",
  "remote_qrzl_limit_down": "Downlink limit (Kbps)",
  "remote_qrzl_limit_up": "Uplink limit (Kbps)",
  "remote_qrzl_ota_url": "OTA check URL",
  "remote_qrzl_unset": "Not set",
  "remote_qrzl_switch_off": "Off",
  "remote_qrzl_switch_on": "On",
  "remote_qrzl_proto_none": "Disabled (NONE)",
  "remote_qrzl_invalid_enum": "Invalid option value",
  "remote_qrzl_invalid_field": "Invalid input (no spaces, within length limit)",
  "remote_qrzl_invalid_interval": "Request interval must be a number",
  "remote_qrzl_invalid_switch": "Invalid switch value",
  "remote_qrzl_invalid_speed": "Rate limit must be a number",
  "remote_note_qrzl": "Saved to the NV keys read by the QRZL cloud-control program (qrzl_app normal / qrzl_vsim cloud SIM) and the program restarts immediately; after reboot it follows the enable setting.\n\n• Enabled: starts the QRZL cloud-control program; Disabled: stops it immediately and kills any stock-started process 15 s after boot (only qrzl_app / qrzl_vsim are managed; jh_* and other components are untouched).\n• Shown fields are the union of the qrzl_* NV keys in this firmware's QRZL template and the keys referenced by the installed qrzl_app/qrzl_vsim binary: cloud protocol (NONE / MQTT / HTTP / XUNYOU_MQTT / XLX / HMM_MQTT / QC_HTTP_POST / CS_HTTP), report type (QICHENG / XUNJI / MY / LD / JIULING / XINPU / XUNYOU), HTTP URL / interval / CS result URL, MQTT type (MQTT_TYPE_1 / KY / XUNYOU) / server / username / password, cloud SIM server / port, secondary auth / disconnect / auto band / rate limits / OTA check URL.\n• Implementations differ between variants: MZ805 qrzl_app only distinguishes empty/NONE (no business cloud thread) from other values (starts the Xunyou MQTT thread) and does not read report type/HTTP/MQTT keys; DZ801/mz804-honyu qrzl_app selects HTTP / MQTT / XLX / HMM_MQTT / QC_HTTP_POST / CS_HTTP and the report type; MZ804 qrzl_vsim uses the cloud SIM server/port.\n• The device-control endpoint devcontrol.szqrzl.com is hard-coded and cannot be changed via NV; protocol NONE only disables the business cloud thread, the device-control thread keeps running.\n\nWarning: the cloud operator may send rate-limit, disconnect, secondary-auth, OTA or shutdown commands. Configure with care.",
  "remote_alk_config": "ALK cloud control",
  "remote_prog_alk_nv": "iccid_check (NV-configured)",
  "remote_prog_alk_hard": "iccid_check (hard-coded)",
  "remote_prog_alk_missing": "ALK cloud-control program not found (iccid_check)",
  "remote_alk_hardcoded": "Hard-coded server URL",
  "remote_alk_serverhost": "Server host",
  "remote_alk_serverport": "Server port",
  "remote_alk_servertport": "TCP port (template key)",
  "remote_alk_path1": "Config API path (path1)",
  "remote_alk_path2": "State API path (path2)",
  "remote_alk_path3": "Info upload path (path3)",
  "remote_alk_path4": "Flow upload path (path4)",
  "remote_alk_path5": "Extra API path 5",
  "remote_alk_path6": "Extra API path 6",
  "remote_alk_path7": "Extra API path 7",
  "remote_alk_path8": "Extra API path 8",
  "remote_alk_path9": "Extra API path 9",
  "remote_alk_invalid_host": "Server host may only contain letters, digits, dots, dashes and underscores (max 63 chars)",
  "remote_alk_invalid_path": "API path must start with '/', contain no spaces and be at most 63 chars",
  "remote_note_alk": "Saved to the NV read by the ALK cloud-control program (iccid_check) and the program restarts immediately; after reboot it follows the enable setting.\n\n• Enabled: starts iccid_check; Disabled: stops it immediately and kills any stock-started process 5 s after boot (only iccid_check is managed).\n• NV-configured variant (e.g. MZ803 v2.1): reads ro NV keys alk_serverhost (server host), alk_serverport (HTTP port), alk_servertport (reserved TCP port), alk_serverpath1..9 (API paths; the stock binary uses 1 findConfig, 2 deviceState, 3 uploadDeviceInfo, 4 flowUpload). Saving writes the ro namespace directly through the NV service and commits it.\n• Hard-coded variant (e.g. MZ803 V3.0-YT-135): the server URL and Basic auth are compiled into iccid_check (the URL extracted from the binary is shown above); they cannot be changed via NV, only enable/disable is available.\n• Both variants gate themselves at boot on ro NV factory_flag (must not be 0) and test_flag (must not be 1); this page does not touch those keys.\n\nWarning: the ALK cloud operator may send SIM-switch, rate-limit, Wi-Fi change, forced reboot or factory-reset commands (depending on the variant). Configure with care.",
  "fota_config": "Upgrade control",
  "fota_prog_ok": "Upgrade service available",
  "fota_prog_missing": "Upgrade service not found",
  "fota_host": "Upgrade server",
  "fota_port": "Upgrade server port",
  "fota_auto_update": "Auto-check for updates",
  "fota_interval_day": "Auto-check interval (days)",
  "fota_allow_roaming": "Allow upgrade while roaming",
  "fota_version": "Current version",
  "fota_invalid_auto": "Invalid auto-check setting",
  "fota_invalid_interval": "Auto-check interval must be between 1 and 365 days",
  "fota_invalid_roaming": "Invalid roaming upgrade setting",
  "fota_not_supported": "Upgrade control is not supported on this device",
  "fota_note": "Saved to the device; rebooting is required after changing the upgrade server or port.\n• Auto-check: when enabled the device checks for new versions periodically; the interval is in days.\n• Roaming upgrade: allows checking and downloading while roaming, which may incur roaming charges.\n\nWarning: the upgrade service contacts a server and downloads installers. Use trusted servers only.",
  "fota_saved_reboot": "Saved. Reboot the device after changing the upgrade server or port.",
  "baseband_read_ok": "Read OK",
  "baseband_saving": "Saving...",
  "baseband_saved": "Saved. Please reboot the device.",
  "baseband_unchanged": "No change",
  "baseband_sn_invalid": "SN must be 14-32 letters or digits",
  "baseband_imei_invalid": "IMEI must be 15 digits",
  "baseband_not_login": "Session expired, please login again",
  "baseband_fail": "Operation failed",
  "baseband_rebooting": "Rebooting...",
  "band_lock": "Band Lock",
  "band_current_reside": "Current Band",
  "band_current_lock": "Locked Bands",
  "band_select": "Select Bands",
  "band_lock_button": "Lock Selected",
  "band_lock_note": "Wait a moment after locking for it to take effect.",
  "band_lock_none": "Unlocked",
  "band_read_failed": "Failed to get band info",
  "band_invalid": "Invalid band selection",
  "band_locking": "Locking...",
  "band_select_empty": "Please select at least one band",
  "band_lock_success": "Band lock succeeded",
  "band_lock_fail": "Band lock failed",
  "band_non_lte": "Non-LTE mode",
  "band_no_reside": "No valid camped band",
  "cell_lock": "Cell Lock",
  "cell_current_arfcn": "Current ARFCN",
  "cell_current_pci": "Current Cell (PCI)",
  "cell_current_band": "Current Band",
  "cell_locked_arfcn": "Locked ARFCN",
  "cell_locked_pci": "Locked Cell (PCI)",
  "cell_lock_state": "Cell Lock State",
  "cell_lock_arfcn": "Lock ARFCN",
  "cell_lock_pci": "Lock Cell (PCI)",
  "cell_lock_enable": "Cell Lock Enable",
  "cell_lock_on": "Lock",
  "cell_lock_off": "Unlock",
  "cell_locked": "Locked",
  "cell_unlocked": "Unlocked",
  "cell_lock_note": "Wait a moment after locking for it to take effect.",
  "cell_lock_submit": "Submit",
  "cell_restore": "Restore",
  "cell_restored": "Restored to current settings",
  "cell_lock_arfcn_required": "ARFCN is required to lock (Cell ID optional)",
  "cell_lock_pci_invalid": "Please enter a valid Cell ID",
  "cell_lock_success": "Cell lock succeeded",
  "cell_lock_fail": "Cell lock failed",
  "cell_read_failed": "Failed to get cell lock info",
  "cell_applying": "Submitting...",
  "cell_neighbors": "Nearby Cells",
  "neighbor_band": "Band",
  "neighbor_arfcn": "ARFCN",
  "neighbor_pci": "Cell (PCI)",
  "neighbor_ci": "Cell ID",
  "neighbor_rsrp": "Signal (RSRP)",
  "neighbor_select": "Select",
  "neighbor_serving": "Current",
  "neighbor_none": "No nearby cell information",
  "neighbor_scanning": "Searching for nearby cells...",
  "neighbor_scanning_eta": "(about {0}s remaining)",
  "neighbor_scanning_elapsed": "({0}s elapsed)",
  "neighbor_idle": "Click \"Refresh\" to search nearby cells",
  "neighbor_read_failed": "Failed to get nearby cell information",
  "neighbor_selected": "ARFCN and Cell filled",
  "cell_neighbors_note": "Click \"Select\" to fill ARFCN and Cell, then click Submit.\nThe nearby cell search usually takes 1-2 minutes; click \"Refresh\" to search again.",
  "cmd_debug": "Command Debug",
  "cmd_debug_mode": "Execution Mode",
  "cmd_debug_mode_at": "AT Command",
  "cmd_debug_mode_shell": "Shell Command",
  "cmd_debug_command": "Command",
  "cmd_debug_common": "Common Commands",
  "cmd_debug_exclusive": "Exclusive Commands",
  "cmd_debug_output": "Output",
  "cmd_debug_exec": "Execute",
  "cmd_debug_clear": "Clear",
  "cmd_debug_empty_cmd": "Please enter a command",
  "cmd_debug_invalid_at": "Command must start with AT",
  "cmd_debug_too_long": "Command is too long",
  "cmd_debug_running": "Executing...",
  "cmd_debug_done": "Done",
  "cmd_debug_fail": "Execution failed",
  "cmd_debug_timeout": "Timed out and terminated",
  "cmd_debug_truncated": "Output truncated",
  "cmd_debug_note_at": "AT mode: sends raw AT commands to the modem and shows the reply.\n• Commands must start with AT, up to 60 characters.\n• \"Common Commands\" lists common 3GPP commands (searchable); \"Exclusive Commands\" lists ZTE extension commands.",
  "cmd_debug_note_shell": "Shell mode: runs commands through the device /bin/sh.\n• 15 seconds timeout per command, about 8KB output limit.\n• Click \"Clear\" to clear the output.",
  "nic_config": "NIC Configuration",
  "nic_current_mode": "Current Mode",
  "nic_mode": "Mode",
  "nic_mode_debug": "Debug Mode (ADB on)",
  "nic_mode_user": "User Mode (RNDIS only)",
  "nic_mode_factory": "AT Only (Factory)",
  "nic_mode_amt": "AMT Mode (Dangerous)",
  "nic_mode_applying": "Switching...",
  "nic_mode_ok": "Switched",
  "nic_mode_fail": "Switch failed",
  "nic_mode_timeout": "Switch timed out, please refresh to check status",
  "nic_mode_usb_off": "Switched; USB network and ADB are now disconnected. Use device WiFi or reboot to recover.",
  "nic_switched_off": "Switched, USB network and ADB disconnected",
  "nic_read_failed": "Failed to get NIC configuration",
  "nic_apply": "Submit",
  "nic_confirm_factory": "After switching to AT Only mode, the USB network and ADB will disconnect and the current USB network will be unavailable (recover via device WiFi or reboot). Continue?",
  "nic_confirm_amt": "AMT mode is risky: the USB network and ADB will disconnect after switching and you may not be able to return through the current connection (recover via device WiFi or reboot). Continue?",
  "nic_config_note": "Mode or function changes re-enumerate USB immediately.\n• RNDIS: universal, works on Windows / Linux / macOS.\n• ECM: mainly for Linux / macOS (needs a driver on Windows).\n• MBIM: not usable on this firmware under Windows.\n• RNDIS / MBIM are saved and persist across reboots; ECM is runtime-only and returns to RNDIS after reboot.",
  "nic_funcs": "Configure port functions",
  "nic_func_adb": "ADB debugging",
  "nic_func_rndis": "Network (RNDIS)",
  "nic_func_diag": "Diagnostics (DIAG)",
  "nic_func_serial": "Serial (SERIAL)",
  "nic_func_acm": "ACM serial",
  "nic_func_apply": "Apply functions",
  "nic_func_invalid": "Select at least one function",
  "nic_func_confirm_no_rndis": "The network function is not selected. After applying, the USB network will be unavailable (recover via ADB or reboot). Continue?",
  "nic_func_confirm_no_adb": "ADB debugging is not selected. After applying, ADB will be unavailable (recover via device WiFi or reboot). Continue?",
  "nic_func_confirm_no_net_no_adb": "Neither the network function nor ADB is selected. After applying, both the USB network and ADB will be unavailable (recover via device WiFi or reboot). Continue?",
  "nic_mode_custom": "(custom)",
  "nic_net_type": "NIC type",
  "nic_net_rndis": "RNDIS (universal)",
  "nic_net_ecm": "ECM (Linux/macOS)",
  "nic_net_mbim": "MBIM (unavailable on Windows)",
  "nic_func_ecm": "Network (ECM)",
  "nic_func_mbim": "Network (MBIM)",
  "nic_net_invalid": "Unsupported NIC type",
  "nic_tip_net_off": "USB network will be turned off",
  "nic_tip_adb_off": "ADB debugging will be turned off",
  "nic_tip_mbim": "MBIM may be unusable on this firmware (Code 43 on Windows)",
  "nic_tip_ecm_win": "Windows has no ECM driver; USB network will be unavailable",
  "nic_tip_sep": ";",
  "nic_net_timeout_lost": "Submitted, but the connection is down; access via device Wi-Fi or reconnect and refresh to confirm."
}
  };

  Z.lang = function () {
    var l = window.CURRENT_LANGUAGE || (document.body && document.body.getAttribute("lang")) || "zh-cn";
    l = String(l).toLowerCase();
    return l.indexOf("en") === 0 ? "en" : "zh-cn";
  };
  Z.hasKey = function (key) {
    return Object.prototype.hasOwnProperty.call(Z.i18n["zh-cn"], key) || Object.prototype.hasOwnProperty.call(Z.i18n["en"], key);
  };
  Z.text = function (key) {
    var d = Z.i18n[Z.lang()] || Z.i18n["zh-cn"];
    return d[key] != null ? d[key] : (Z.i18n["zh-cn"][key] != null ? Z.i18n["zh-cn"][key] : key);
  };

  /* jQuery i18n: override lookups for our added/overridden keys so the stock
   * .translate() pass resolves them, including after a language switch. */
  Z.ensureI18n = function () {
    if (!window.jQuery || !jQuery.i18n || !jQuery.i18n.prop) { return false; }
    if (jQuery.i18n.prop.__z39ext) { return true; }
    var orig = jQuery.i18n.prop;
    function zprop(key) {
      if (Z.hasKey(key)) {
        var val = Z.text(key);
        if (arguments.length > 1) {
          var args = Array.prototype.slice.call(arguments, 1);
          val = String(val).replace(/\{(\d+)\}/g, function (m, idx) {
            var a = args[parseInt(idx, 10)];
            return (a == null || typeof a === "object") ? m : String(a);
          });
        }
        return val;
      }
      return orig.apply(this, arguments);
    }
    zprop.__z39ext = true;
    jQuery.i18n.prop = zprop;
    return true;
  };

  /* Keys that override stock translations (branding / SIM slot labels). */
  Z.overrideKeys = {
    copyright: true, sim_select: true, sim_type_RSIM_only: true,
    sim_type_ESIM1_only: true, sim_type_ESIM2_only: true, sim_type_ESIM3_only: true
  };
  Z.applyOverrides = function () {
    var els = document.querySelectorAll("[data-trans]");
    for (var i = 0; i < els.length; i++) {
      var k = els[i].getAttribute("data-trans");
      if (k && Object.prototype.hasOwnProperty.call(Z.overrideKeys, k)) {
        var val = Z.text(k);
        if (els[i].innerHTML !== val) { els[i].innerHTML = val; }
      }
    }
  };

  /* Register our routes into the stock route table (ext/menu or ext/menu_pppoe). */
  function noteMenuSdk(arr) {
    if (!arr || typeof arr.length !== "number") { return; }
    for (var i = 0; i < arr.length; i++) {
      if (arr[i] && arr[i].hash === "#band_selection") { Z.hasBandSelection = true; return; }
    }
  }
  function isRemoMenu(arr) {
    for (var i = 0; i < arr.length; i++) {
      if (arr[i] && arr[i].hash === "#device_setting") { return true; }
    }
    return false;
  }
  /* Remove stock routes that duplicate / conflict with z39ext pages:
     #lock_band ("频段设置") is a xinxun-series stock band page replaced by
     our #band_lock tool page. Entries must be spliced in place because the
     stock menu module keeps the same array reference. */
  function removeBlockedRoutes(arr) {
    if (!arr || typeof arr.length !== "number") { return; }
    for (var i = arr.length - 1; i >= 0; i--) {
      if (arr[i] && arr[i].hash === "#lock_band") { arr.splice(i, 1); }
    }
  }
  function addRoutes(arr) {
    if (!arr || typeof arr.length !== "number") { return; }
    removeBlockedRoutes(arr);
    noteMenuSdk(arr);
    var remo = isRemoMenu(arr);
    if (remo) { Z.remo = true; }
    var src = remo ? Z.remoRoutes : Z.routes;
    for (var i = 0; i < src.length; i++) {
      var r = src[i], exists = false;
      for (var j = 0; j < arr.length; j++) {
        if (arr[j] && arr[j].hash === r.hash) { exists = true; break; }
      }
      if (!exists) { arr.push(r); }
    }
  }
  function patchDefinedMenus() {
    if (!window.require) { return false; }
    var patched = false;
    try {
      if (require.defined) {
        var names = ["ext/menu", "ext/menu_pppoe"];
        for (var i = 0; i < names.length; i++) {
          if (require.defined(names[i])) {
            addRoutes(require(names[i]));
            patched = true;
          }
        }
      }
    } catch (e) {}
    try {
      var ctxs = window.require.s && require.s.contexts;
      for (var ck in ctxs) {
        if (!Object.prototype.hasOwnProperty.call(ctxs, ck)) { continue; }
        var def = ctxs[ck].defined;
        for (var id in def) {
          if (!Object.prototype.hasOwnProperty.call(def, id)) { continue; }
          if (/\/menu(_pppoe)?$/.test(id) || id === "menu" || id === "menu_pppoe") {
            addRoutes(def[id]);
            patched = true;
          }
        }
      }
    } catch (e2) {}
    return patched;
  }
  var patchTries = 0;
  var patchTimer = setInterval(function () {
    patchDefinedMenus();
    try { hideLockBand(); } catch (eH) {}
    if (Z.remo) { try { Z.injectMenu(); } catch (eR) {} }
    patchTries++;
    if (patchTries > 600) { clearInterval(patchTimer); }
  }, 50);

  function apiBase() {
    var host = window.location.hostname || "192.168.100.1";
    return window.location.protocol + "//" + host + ":39";
  }
  /* The remote-control page is offered only when z39webd runs with an
   * explicit -o profile: "szxf" (terminal_mgmt) or "remo" (REMO DM service).
   * /optimize/status returns the active profile in "profile" (and the same
   * backend in "remote" for compatibility). */
  function addPageRoute(hash, path, key) {
    var has = false, i;
    for (i = 0; i < Z.routes.length; i++) { if (Z.routes[i].hash === hash) { has = true; break; } }
    if (!has) { Z.routes.push({ hash: hash, path: path, level: "3", parent: "#local_set", requireLogin: true, checkSIMStatus: false }); }
    has = false;
    for (i = 0; i < Z.remoRoutes.length; i++) { if (Z.remoRoutes[i].hash === hash) { has = true; break; } }
    if (!has) { Z.remoRoutes.push({ hash: hash, path: path, level: "3", parent: "#device_setting", requireLogin: true, checkSIMStatus: false }); }
    has = false;
    for (i = 0; i < Z.menuItems.length; i++) { if (Z.menuItems[i].href === hash) { has = true; break; } }
    if (!has) {
      var item = { href: hash, key: key };
      /* 升级控制 is placed right before 远控配置 */
      var at = -1;
      if (hash === "#fota_config") {
        for (i = 0; i < Z.menuItems.length; i++) { if (Z.menuItems[i].href === "#remote_config") { at = i; break; } }
      }
      if (at >= 0) { Z.menuItems.splice(at, 0, item); } else { Z.menuItems.push(item); }
    }
  }
  function probeFota() {
    try {
      var x = new XMLHttpRequest();
      x.open("GET", apiBase() + "/fota/status", true);
      x.onreadystatechange = function () {
        if (x.readyState !== 4) { return; }
        var r = null;
        try { r = JSON.parse(x.responseText); } catch (e) {}
        Z.fotaChecked = true;
        Z.fotaSupported = !!(r && r.result === "success" && r.available);
        if (Z.fotaSupported) {
          addPageRoute("#fota_config", "z39ext/fota_config", "fota_config");
          try { patchDefinedMenus(); } catch (e1) {}
          try { Z.injectMenu(); } catch (e2) {}
          if ((window.location.hash || "") === "#fota_config") {
            try { window.location.replace("#more"); window.location.replace("#fota_config"); } catch (e3) {}
          }
        } else {
          try { Z.injectMenu(); } catch (e4) {}
        }
      };
      x.send();
    } catch (e) {}
  }
  function probeCapability() {
    try {
      var x = new XMLHttpRequest();
      x.open("GET", apiBase() + "/optimize/status", true);
      x.onreadystatechange = function () {
        if (x.readyState !== 4) { return; }
        var r = null;
        try { r = JSON.parse(x.responseText); } catch (e) {}
        Z.remoteChecked = true;
        if (!r) { Z.fotaChecked = true; try { Z.injectMenu(); } catch (e0) {} return; }
        Z.optimizeProfile = r.profile ? String(r.profile) : "";
        if (r.remote) { Z.remoteMode = String(r.remote); }
        else if (Z.optimizeProfile === "szxf" || Z.optimizeProfile === "remo") { Z.remoteMode = Z.optimizeProfile; }
        else { Z.remoteMode = ""; }
        if (!Z.remoteMode) { Z.fotaChecked = true; try { Z.injectMenu(); } catch (e1) {} return; }
        Z.remoteSupported = true;
        addPageRoute("#remote_config", "z39ext/remote_config", "remote_config");
        try { patchDefinedMenus(); } catch (e2) {}
        try { Z.injectMenu(); } catch (e3) {}
        if (Z.remoteMode === "remo") {
          if (r.fota === true) {
            Z.fotaChecked = true;
            Z.fotaSupported = true;
            addPageRoute("#fota_config", "z39ext/fota_config", "fota_config");
            try { patchDefinedMenus(); } catch (eF1) {}
            try { Z.injectMenu(); } catch (eF2) {}
            if ((window.location.hash || "") === "#fota_config") {
              try { window.location.replace("#more"); window.location.replace("#fota_config"); } catch (eF3) {}
            }
          } else if (typeof r.fota === "undefined") {
            probeFota();
          } else {
            Z.fotaChecked = true;
            Z.fotaSupported = false;
            try { Z.injectMenu(); } catch (eF4) {}
          }
        } else {
          Z.fotaChecked = true;
          Z.fotaSupported = false;
          try { Z.injectMenu(); } catch (e4) {}
        }
      };
      x.send();
    } catch (e) { Z.remoteChecked = true; Z.fotaChecked = true; try { Z.injectMenu(); } catch (e5) {} }
  }
  function i18nText(key, fallback) {
    try {
      if (window.jQuery && jQuery.i18n && jQuery.i18n.prop) {
        var t = jQuery.i18n.prop(key);
        if (t && t !== key) { return t; }
      }
    } catch (e) {}
    return fallback;
  }
  /* Adapt the z39ext tool pages' sidebar to the running SDK:
     F231-style SDKs list 网络频段选择 (#band_selection) where MZ805-style ones list FOTA/USSD/DDNS. */
  function adaptSidebar(ul) {
    if (ul.getAttribute("data-z39ext-sdk") === "1") { return; }
    var drops = ul.querySelectorAll('a[href="#usat"], a[href="#fota"], a[href="#dynamic_dns"], a[href="#band_selection"]');
    for (var i = 0; i < drops.length; i++) {
      var li = drops[i].parentNode;
      if (li && li.parentNode === ul) { ul.removeChild(li); }
    }
    ul.setAttribute("data-z39ext-sdk", "1");
  }
  /* Hide stock features that duplicate the z39ext pages on band_selection SDKs:
     the AT command box (#frmAtCmd, no NV switch), the IMEI setter (.setImei) and
     the "频段选择" sidebar links (#band_selection, mostly not bound to the NV switch). */
  function hideConflicts() {
    var at = document.getElementById("frmAtCmd");
    if (at && at.style.display !== "none") { at.style.display = "none"; }
    var si = document.querySelectorAll(".setImei");
    for (var i = 0; i < si.length; i++) {
      if (si[i].style.display !== "none") { si[i].style.display = "none"; }
    }
    var tf = document.querySelector(".setTTLForm");
    if (tf && tf.style.display !== "none") { tf.style.display = "none"; }
    var links = document.querySelectorAll('.nav_right a[href="#band_selection"]');
    for (var j = 0; j < links.length; j++) {
      var li = links[j].parentNode;
      if (li && li.tagName === "LI" && li.style.display !== "none") { li.style.display = "none"; }
    }
    var hs = document.querySelectorAll("#container h3");
    for (var k = 0; k < hs.length; k++) {
      if ((hs[k].textContent || "").replace(/\s+/g, "") === "基带调试" && hs[k].style.display !== "none") { hs[k].style.display = "none"; }
    }
  }

  /* REMO / UFI UI: sidebars are hardcoded in tmpl/*.html (.nav_right ul).
     Append our items to the "高级设置" group sidebar (#device_setting pages)
     and complete our own remo templates' sidebar (ul[data-z39ext-remo="1"]). */
  function remoLinkExists(ul, href) {
    return !!(ul.querySelector && ul.querySelector('a[href="' + href + '"]'));
  }
  function injectRemoMenu() {
    if (!document.querySelectorAll) { return; }
    var uls = document.querySelectorAll(".nav_right ul");
    for (var i = 0; i < uls.length; i++) {
      var ul = uls[i];
      var own = ul.getAttribute("data-z39ext-remo") === "1";
      var stock = false;
      if (!own && ul.querySelector) {
        stock = !!(ul.querySelector('a[href="#sleep_mode"]') && ul.querySelector('a[href="#others"]'));
      }
      if (!own && !stock) { continue; }
      /* our own templates carry static #remote_config / #fota_config <li>;
       * hide them when the page is not available */
      if (own && Z.remoteChecked && !Z.remoteSupported) {
        var remLinks = ul.querySelectorAll ? ul.querySelectorAll('a[href="#remote_config"]') : [];
        for (var rl = 0; rl < remLinks.length; rl++) {
          var rli = remLinks[rl].parentNode;
          if (rli && rli.parentNode === ul) { rli.style.display = "none"; }
        }
      }
      if (own) {
        var fotaLinks = ul.querySelectorAll ? ul.querySelectorAll('a[href="#fota_config"]') : [];
        for (var fl = 0; fl < fotaLinks.length; fl++) {
          var fli = fotaLinks[fl].parentNode;
          if (fli && fli.parentNode === ul) { fli.style.display = Z.fotaSupported ? "" : "none"; }
        }
      }
      /* hide stock OTA / USSD / DDNS entries; our pages provide the replacement features */
      var hides = ul.querySelectorAll ? ul.querySelectorAll('a[href="#ota_update"], a[href="#ussd"], a[href="#ddns"]') : [];
      for (var h = 0; h < hides.length; h++) {
        var hli = hides[h].parentNode;
        if (hli && hli.parentNode === ul) { hli.style.display = "none"; }
      }
      /* insert after the 防火墙/NAT entry (same position as the standard ZTE hook),
       * keeping 省电 / 路由 / 防火墙 / z39ext / 导入导出配置 / 其他 order */
      var anchor = ul.querySelector ? ul.querySelector('a[href="#firewall"]') : null;
      var afterLi = anchor ? anchor.parentNode : null;
      if (afterLi && afterLi.parentNode !== ul) { afterLi = null; }
      for (var k = 0; k < Z.menuItems.length; k++) {
        var it = Z.menuItems[k];
        if (it.href === "#remote_config" && !Z.remoteSupported) { continue; }
        if (it.href === "#fota_config" && !Z.fotaSupported) { continue; }
        if (remoLinkExists(ul, it.href)) { continue; }
        var li = document.createElement("li");
        li.setAttribute("data-z39ext", "1");
        var aa = document.createElement("a");
        aa.setAttribute("href", it.href);
        aa.setAttribute("data-trans", it.key);
        aa.textContent = Z.text(it.key);
        li.appendChild(aa);
        /* keep Z.menuItems order also when some entries are already present
           in the page sidebar (own templates include all entries statically;
           stock REMO pages receive the z39ext items here) */
        var prevLi = null, nextLi = null, n, pa, na, pv, nx;
        for (n = k - 1; n >= 0; n--) {
          pv = Z.menuItems[n];
          if (pv.href === "#remote_config" && !Z.remoteSupported) { continue; }
          if (pv.href === "#fota_config" && !Z.fotaSupported) { continue; }
          pa = ul.querySelector ? ul.querySelector('a[href="' + pv.href + '"]') : null;
          if (pa && pa.parentNode && pa.parentNode.parentNode === ul) { prevLi = pa.parentNode; break; }
        }
        if (!prevLi) {
          for (n = k + 1; n < Z.menuItems.length; n++) {
            nx = Z.menuItems[n];
            if (nx.href === "#remote_config" && !Z.remoteSupported) { continue; }
            if (nx.href === "#fota_config" && !Z.fotaSupported) { continue; }
            na = ul.querySelector ? ul.querySelector('a[href="' + nx.href + '"]') : null;
            if (na && na.parentNode && na.parentNode.parentNode === ul) { nextLi = na.parentNode; break; }
          }
        }
        if (prevLi) { ul.insertBefore(li, prevLi.nextSibling); }
        else if (nextLi) { ul.insertBefore(li, nextLi); }
        else if (afterLi) { ul.insertBefore(li, afterLi.nextSibling); }
        else { ul.appendChild(li); }
      }
    }
  }

  /* Hide stock xinxun-series entries that are replaced by z39ext pages:
     the "频段设置" link (<a data-trans="band_info" href="#lock_band">) is
     hard-coded in several stock subpg templates (adm_lan, adm_others,
     firewall, wifi_sleep_mode, ota_update, lock_band). */
  function hideLockBand() {
    if (!document.querySelectorAll) { return; }
    var links = document.querySelectorAll('a[href="#lock_band"], a[data-trans="band_info"]');
    for (var i = 0; i < links.length; i++) {
      var a = links[i];
      var href = a.getAttribute("href");
      var tr = a.getAttribute("data-trans");
      if (href !== "#lock_band" && tr !== "band_info") { continue; }
      var li = a.parentNode;
      if (li && li.tagName === "LI") {
        if (li.style.display !== "none") { li.style.display = "none"; }
      }
      if (a.style.display !== "none") { a.style.display = "none"; }
    }
  }
  function guardBlockedHash() {
    var h = window.location.hash || "";
    if (h === "#lock_band" || h.indexOf("#lock_band?") === 0 || h.indexOf("#lock_band&") === 0) {
      window.location.replace("#more");
      return true;
    }
    return false;
  }
  function ensureExtraCss() {
    if (document.getElementById("z39ext-extra-css")) { return; }
    try {
      var st = document.createElement("style");
      st.id = "z39ext-extra-css";
      st.type = "text/css";
      st.appendChild(document.createTextNode(
        'a[href="#lock_band"]{display:none !important;}' +
        '.form-body .form-note .notes-content li,.form-note .notes-content li{white-space:pre-line;line-height:1.8;padding-top:3px;padding-bottom:3px;background-position:0 8px;}'
      ));
      (document.head || document.getElementsByTagName("head")[0]).appendChild(st);
    } catch (e) {}
  }

  /* Inject the z39ext menu entries into the stock advanced-settings sidebar,
     keeping the order: firewall -> baseband -> band_lock -> cell_lock ->
     cmd_debug -> nic_config -> fota_config -> remote_config -> stock items
     (fota/usat/ddns/more). */
  Z.injectMenu = function () {
    if (!document.querySelectorAll) { return; }
    hideLockBand();
    if (Z.remo) { injectRemoMenu(); }
    var zuls = document.querySelectorAll('#innerContainer[data-z39ext="1"] .nav_right ul');
    for (var zi = 0; zi < zuls.length; zi++) { adaptSidebar(zuls[zi]); }
    if (Z.hasBandSelection) { hideConflicts(); }
    function findMenuLi(ul, href) {
      var a = ul.querySelector('a[href="' + href + '"]');
      if (!a) { return null; }
      var p = a.parentNode;
      return (p && p.parentNode === ul) ? p : null;
    }
    var uls = document.querySelectorAll(".nav_right ul");
    for (var i = 0; i < uls.length; i++) {
      var ul = uls[i];
      var fw = null;
      var lis = ul.children || [];
      for (var j = 0; j < lis.length; j++) {
        var a = lis[j].querySelector ? lis[j].querySelector('a[href="#filter_main"]') : null;
        if (a) { fw = lis[j]; break; }
      }
      if (!fw) { continue; }
      /* our pages replace OTA / USSD / DDNS: hide the stock entries as well */
      var shides = ul.querySelectorAll('a[href="#fota"], a[href="#usat"], a[href="#dynamic_dns"]');
      for (var sh = 0; sh < shides.length; sh++) {
        var sli = shides[sh].parentNode;
        if (sli && sli.parentNode === ul) { sli.style.display = "none"; }
      }
      {
        var sf = ul.querySelectorAll('a[href="#fota_config"]');
        for (var sfi = 0; sfi < sf.length; sfi++) {
          var sfli = sf[sfi].parentNode;
          if (sfli && sfli.parentNode === ul) { sfli.style.display = Z.fotaSupported ? "" : "none"; }
        }
      }
      for (var k = 0; k < Z.menuItems.length; k++) {
        var it = Z.menuItems[k];
        if (it.href === "#fota_config" && !Z.fotaSupported) { continue; }
        if (findMenuLi(ul, it.href)) { continue; }
        var li = document.createElement("li");
        li.setAttribute("data-z39ext", "1");
        var aa = document.createElement("a");
        aa.setAttribute("href", it.href);
        aa.setAttribute("data-trans", it.key);
        aa.textContent = Z.text(it.key);
        li.appendChild(aa);
        var nextLi = null, prevLi = null, n, nl;
        for (n = k + 1; n < Z.menuItems.length; n++) {
          nl = findMenuLi(ul, Z.menuItems[n].href);
          if (nl) { nextLi = nl; break; }
        }
        if (nextLi) { ul.insertBefore(li, nextLi); continue; }
        for (n = k - 1; n >= 0; n--) {
          nl = findMenuLi(ul, Z.menuItems[n].href);
          if (nl) { prevLi = nl; break; }
        }
        if (prevLi) { ul.insertBefore(li, prevLi.nextSibling); continue; }
        ul.insertBefore(li, fw.nextSibling);
      }
    }
  };

  var observed = false;
  function watchContainer() {
    if (observed) { return; }
    var c = document.getElementById("container");
    if (!c || !window.MutationObserver) { return; }
    observed = true;
    try {
      new MutationObserver(function () { Z.injectMenu(); }).observe(c, { childList: true, subtree: true });
    } catch (e) {}
  }
  function boot() {
    try { guardBlockedHash(); } catch (eGB) {}
    ensureExtraCss();
    Z.ensureI18n();
    Z.applyOverrides();
    Z.injectMenu();
    probeCapability();
    watchContainer();
    var delays = [80, 250, 600, 1200, 2200];
    for (var di = 0; di < delays.length; di++) {
      (function (ms) { setTimeout(function () { Z.ensureI18n(); Z.applyOverrides(); Z.injectMenu(); }, ms); })(delays[di]);
    }
  }
  try { guardBlockedHash(); } catch (eGH) {}
  if (document.readyState === "loading") {
    document.addEventListener("DOMContentLoaded", boot);
  } else {
    boot();
  }
  document.addEventListener("hashchange", function () {
    if (guardBlockedHash()) { return; }
    setTimeout(function () { hideLockBand(); Z.injectMenu(); }, 0);
  }, true);
  document.addEventListener("click", function (e) {
    var t = e.target;
    while (t && t !== document) {
      if (t.tagName === "A") {
        var href = t.getAttribute("href");
        if (href === "#lock_band") {
          e.preventDefault();
          if (e.stopImmediatePropagation) { e.stopImmediatePropagation(); } else { e.stopPropagation(); }
          hideLockBand();
          return false;
        }
      }
      t = t.parentNode;
    }
  }, true);

  var i18nTries = 0;
  var i18nTimer = setInterval(function () {
    if (Z.ensureI18n()) { clearInterval(i18nTimer); return; }
    if (++i18nTries > 600) { clearInterval(i18nTimer); }
  }, 50);

  /* Install the i18n override as early as possible (when jq_i18n loads). */
  try {
    if (window.requirejs) {
      var prevOnLoad = requirejs.onResourceLoad;
      requirejs.onResourceLoad = function (context, map, depArray) {
        try {
          if (map && (map.name === "ext/menu" || map.name === "ext/menu_pppoe" || map.name === "config/ufi/menu" || map.name === "config/menu_pppoe" || map.name === "config/menu_4ggateway")) {
            var arr = (context && context.defined) ? context.defined[map.name] : null;
            if (!arr) { arr = require(map.name); }
            addRoutes(arr);
          }
        } catch (e1) {}
        try {
          if (map && (map.name === "jq_i18n" || map.name === "jquery" || map.name === "language")) {
            Z.ensureI18n();
            Z.applyOverrides();
          }
        } catch (e0) {}
        if (prevOnLoad) { return prevOnLoad.apply(this, arguments); }
      };
    }
  } catch (e00) {}

  /* Keep the stock service helper from throwing on non-JSON error bodies
   * (mirrors the defensive JSON.parse wrapper used by the integrated build). */
  try {
    if (window.jQuery && jQuery.parseJSON && !jQuery.parseJSON.__z39ext) {
      var origParse = jQuery.parseJSON;
      var zParse = function () {
        try { return origParse.apply(this, arguments); }
        catch (e) { return { errorType: "Unknown" }; }
      };
      zParse.__z39ext = true;
      jQuery.parseJSON = zParse;
    }
  } catch (e3) {}
})();
