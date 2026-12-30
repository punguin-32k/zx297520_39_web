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
define(["jquery", "knockout", "set", "service"], function ($, ko, set, service) {
  "use strict";

  function RemoteViewModel() {
    this.hasUpdateCheck = set.HAS_UPDATE_CHECK;
    this.hasUssd = set.HAS_USSD;
    this.hasDdns = set.DDNS_SUPPORT;
    this.isDataCard = set.PRODUCT_TYPE === "DATACARD";
  }

  function apiBase() {
    var host = window.location.hostname || "192.168.100.1";
    return window.location.protocol + "//" + host + ":39";
  }

  function ti(key, fallback) {
    try {
      if ($.i18n && $.i18n.prop) {
        var text = $.i18n.prop(key);
        if (text && text !== key) { return text; }
      }
    } catch (e) {}
    return fallback;
  }

  function showMsg(text, ok) {
    $("#remoteMsg").text(text || "").css("color", ok ? "#3f6b32" : "#9b3d2e");
  }

  function showMqttMsg(text, ok) {
    $("#mqttMsg").text(text || "").css("color", ok ? "#3f6b32" : "#9b3d2e");
  }

  function errorText(r) {
    var code = r && r.error ? String(r.error) : "";
    if (code === "not_login") { return ti("remote_not_login", "登录状态失效，请重新登录"); }
    if (code === "invalid_server_name") { return ti("remote_invalid_name", "请输入服务器域名"); }
    if (code === "invalid_uri") { return ti("remote_invalid_uri", "请输入服务器地址"); }
    if (code === "invalid_port") { return ti("remote_invalid_port", "端口必须为 1-65535 的数字"); }
    if (code === "invalid_username") { return ti("remote_invalid_username", "请输入用户名"); }
    if (code === "invalid_password") { return ti("remote_invalid_password", "请输入密码"); }
    if (code === "invalid_report_time") { return ti("remote_invalid_report_time", "上报间隔必须为 10-29999999 之间的数字"); }
    if (code === "invalid_table") { return ti("remote_invalid_table", "上报表必须为 1-45 的逗号分隔数字，最长 127 字符"); }
    if (code === "invalid_whitelist") { return ti("remote_invalid_whitelist", "白名单必须为空或以分号分隔的 MAC 地址（如 AA-BB-CC-DD-EE-FF）"); }
    if (code === "invalid_protocol_type" || code === "invalid_http_request_type" || code === "invalid_mqtt_type") {
      return ti("remote_qrzl_invalid_enum", "选项值无效");
    }
    if (code === "invalid_http_path" || code === "invalid_http_cs_result_path" || code === "invalid_mqtt_server" ||
        code === "invalid_mqtt_username" || code === "invalid_mqtt_password" || code === "invalid_vsim_ip" || code === "invalid_ota_url") {
      return ti("remote_qrzl_invalid_field", "输入内容无效（不能包含空格且不超过长度限制）");
    }
    if (code === "invalid_request_interval") { return ti("remote_qrzl_invalid_interval", "请求间隔必须为数字"); }
    if (code === "invalid_switch") { return ti("remote_qrzl_invalid_switch", "开关值无效"); }
    if (code === "invalid_speed") { return ti("remote_qrzl_invalid_speed", "限速必须为数字"); }
    if (code === "invalid_server_host") { return ti("remote_alk_invalid_host", "服务器域名仅支持字母、数字、点、横线与下划线，最长 63 字符"); }
    if (code === "invalid_server_path") { return ti("remote_alk_invalid_path", "接口路径必须以 / 开头，不能包含空格，最长 63 字符"); }
    if (code === "not_supported") { return ti("remote_not_supported", "当前设备不支持远控配置"); }
    return ti("remote_fail", "操作失败");
  }

  function api(path, data) {
    return $.ajax({
      url: apiBase() + path,
      type: data ? "POST" : "GET",
      data: data || {},
      dataType: "json",
      cache: false,
      timeout: 15000
    });
  }

  var startTimer = null;
  var curMode = "";
  var curCaps = null;

  function showRow(id, on) {
    var el = document.getElementById(id);
    if (el) { el.style.display = on ? "" : "none"; }
  }

  function fillSelect(id, list, cur) {
    var el = document.getElementById(id);
    if (!el) { return; }
    while (el.firstChild) { el.removeChild(el.firstChild); }
    var has = false, i;
    for (i = 0; i < list.length; i++) {
      var op = document.createElement("option");
      op.value = list[i].v;
      op.textContent = list[i].t;
      el.appendChild(op);
      if (list[i].v === cur) { has = true; }
    }
    if (!has) {
      var o2 = document.createElement("option");
      o2.value = cur;
      o2.textContent = cur ? cur : ti("remote_qrzl_unset", "未设置");
      el.insertBefore(o2, el.firstChild);
    }
    el.value = cur;
  }

  function protoOptions(c) {
    var vals = ["MQTT", "HTTP", "XUNYOU_MQTT", "XLX", "HMM_MQTT", "QC_HTTP_POST", "CS_HTTP"];
    var out = [{ v: "NONE", t: ti("remote_qrzl_proto_none", "禁用（NONE）") }];
    for (var i = 0; i < vals.length; i++) { out.push({ v: vals[i], t: vals[i] }); }
    return out;
  }

  function enumOptions(vals, withUnset) {
    var out = [];
    if (withUnset) { out.push({ v: "", t: ti("remote_qrzl_unset", "未设置") }); }
    for (var i = 0; i < vals.length; i++) { out.push({ v: vals[i], t: vals[i] }); }
    return out;
  }

  function swOptions() {
    return [
      { v: "0", t: ti("remote_qrzl_switch_off", "关闭") },
      { v: "1", t: ti("remote_qrzl_switch_on", "开启") }
    ];
  }

  function swCur(v) {
    if (v === "0" || v === "1") { return v; }
    return v ? v : "0";
  }

  function renderQrzl(r, on) {
    var box = document.getElementById("qrzlBox");
    if (box) { box.style.display = on ? "" : "none"; }
    if (!on) { return; }
    var c = r.caps || {}, g = r.cfg || {};
    fillSelect("qrProto", protoOptions(c), g.protocol_type || "");
    fillSelect("qrHttpType", enumOptions(["QICHENG", "XUNJI", "MY", "LD", "JIULING", "XINPU", "XUNYOU"], true), g.http_request_type || "");
    $("#qrHttpPath").val(g.http_path || "");
    $("#qrInterval").val(g.request_interval || "");
    $("#qrHttpCs").val(g.http_cs_result_path || "");
    fillSelect("qrMqttType", enumOptions(["MQTT_TYPE_1", "KY", "XUNYOU"], true), g.mqtt_type || "");
    $("#qrMqttServer").val(g.mqtt_server || "");
    $("#qrMqttUser").val(g.mqtt_username || "");
    $("#qrMqttPass").val(g.mqtt_password || "");
    $("#qrVsimIp").val(g.vsim_cloud_ip || "");
    $("#qrVsimPort").val(g.vsim_cloud_port || "");
    fillSelect("qrAuth", swOptions(), swCur(g.authentic_switch));
    fillSelect("qrDisconn", swOptions(), swCur(g.user_net_disconnect));
    fillSelect("qrBand", swOptions(), swCur(g.lte_band_auto_switch));
    $("#qrLimitDown").val(g.limit_down_speed || "");
    $("#qrLimitUp").val(g.limit_up_speed || "");
    $("#qrOtaUrl").val(g.ota_check_url || "");
    showRow("qrRowProto", !!c.proto);
    showRow("qrRowHttpType", !!c.http_type);
    showRow("qrRowHttpPath", !!c.http_path);
    showRow("qrRowInterval", !!c.http_interval);
    showRow("qrRowHttpCs", !!c.http_cs);
    showRow("qrRowMqttType", !!c.mqtt_type);
    showRow("qrRowMqttServer", !!c.mqtt_srv);
    showRow("qrRowMqttUser", !!c.mqtt_srv);
    showRow("qrRowMqttPass", !!c.mqtt_srv);
    showRow("qrRowVsimIp", !!c.vsim);
    showRow("qrRowVsimPort", !!c.vsim);
    showRow("qrRowAuth", !!c.auth);
    showRow("qrRowDisconn", !!c.disconn);
    showRow("qrRowBand", !!c.band);
    showRow("qrRowLimitDown", !!c.limit);
    showRow("qrRowLimitUp", !!c.limit);
    showRow("qrRowOtaUrl", !!c.ota_url);
  }
  function renderAlk(r, on) {
    var box = document.getElementById("alkBox");
    if (box) { box.style.display = on ? "" : "none"; }
    if (!on) { return; }
    var c = r.caps || {}, g = r.cfg || {};
    var hard = r.variant === "hardcoded";
    $("#alkHost").val(g.serverhost || "");
    $("#alkPort").val(g.serverport || "");
    $("#alkTport").val(g.servertport || "");
    showRow("alkRowHost", !!c.serverhost);
    showRow("alkRowPort", !!c.serverport);
    showRow("alkRowTport", !!c.servertport);
    for (var i = 1; i <= 9; i++) {
      $("#alkPath" + i).val(g["serverpath" + i] || "");
      showRow("alkRowPath" + i, !!c["serverpath" + i]);
    }
    showRow("alkRowHard", hard);
    if (hard) {
      var hu = r.hardcoded_url ? String(r.hardcoded_url) : "";
      $("#alkHardUrl").text(hu ? hu : ti("remote_qrzl_unset", "未设置"));
    }
  }
  function stopStartTimer() {
    if (startTimer) { clearTimeout(startTimer); startTimer = null; }
  }
  function scheduleStartPoll(state) {
    stopStartTimer();
    if (state !== "starting") { return; }
    if (!document.getElementById("remoteForm")) { return; }
    startTimer = setTimeout(function () {
      startTimer = null;
      if (document.getElementById("remoteForm")) { refresh(false); }
    }, 1000);
  }

  function render(r) {
    var state = r.state || "stopped";
    var remo = r.mode === "remo";
    var qrzl = r.mode === "qrzl";
    var alk = r.mode === "alk";
    curMode = r.mode ? String(r.mode) : "";
    curCaps = (qrzl || alk) ? (r.caps || {}) : null;
    var gen = r.gen ? String(r.gen).toLowerCase() : "";
    var genLabel = gen === "a" ? ti("remote_gen_a", "早期 REMO-A")
      : (gen === "b" ? ti("remote_gen_b", "中期 REMO-B")
      : (gen === "c" ? ti("remote_gen_c", "晚期 REMO-C") : ""));
    var dmTitle = document.getElementById("remoteDmTitle");
    if (dmTitle) {
      if (remo) {
        dmTitle.setAttribute("data-trans", "remote_dm_config");
        dmTitle.textContent = ti("remote_dm_config", "DM连接配置");
      } else if (qrzl) {
        dmTitle.setAttribute("data-trans", "remote_qrzl_config");
        dmTitle.textContent = ti("remote_qrzl_config", "QRZL云控配置");
      } else if (alk) {
        dmTitle.setAttribute("data-trans", "remote_alk_config");
        dmTitle.textContent = ti("remote_alk_config", "ALK云控配置");
      } else {
        dmTitle.setAttribute("data-trans", "remote_config");
        dmTitle.textContent = ti("remote_config", "远控配置");
      }
    }
    if (qrzl) {
      if (r.available) {
        var vlabel = r.variant === "vsim" ? ti("remote_prog_qrzl_vsim", "qrzl_vsim（云卡）") : ti("remote_prog_qrzl_app", "qrzl_app（普通）");
        $("#remoteProgram").text(ti("remote_prog_qrzl_ok", "云控程序可用") + "：" + vlabel + (r.client ? " " + r.client : "") + (r.version ? "（" + r.version + "）" : "")).css("color", "#3f6b32");
      } else {
        $("#remoteProgram").text(ti("remote_prog_qrzl_missing", "未找到 QRZL 云控程序（qrzl_app / qrzl_vsim）")).css("color", "#9b3d2e");
      }
    } else if (alk) {
      if (r.available) {
        var alabel = r.variant === "hardcoded" ? ti("remote_prog_alk_hard", "iccid_check（硬编码）") : ti("remote_prog_alk_nv", "iccid_check（NV 配置）");
        $("#remoteProgram").text(ti("remote_prog_qrzl_ok", "云控程序可用") + "：" + alabel + (r.client ? " " + r.client : "")).css("color", "#3f6b32");
      } else {
        $("#remoteProgram").text(ti("remote_prog_alk_missing", "未找到 ALK 云控程序（iccid_check）")).css("color", "#9b3d2e");
      }
    } else if (r.available) {
      $("#remoteProgram").text(remo ? ti("remote_prog_remo", "DM 服务可用") + (genLabel ? "（" + genLabel + "）" : "") : ti("remote_prog_ok", "远控程序可用，当前远控受到支持")).css("color", "#3f6b32");
    } else {
      $("#remoteProgram").text(remo ? ti("remote_prog_remo_missing", "未找到 DM 服务程序，当前固件不支持 DM") : ti("remote_prog_missing", "远控文件不存在")).css("color", "#9b3d2e");
    }
    $("#remoteEnabled").val(r.enabled ? "1" : "0");
    $("#remoteName").val(r.server_name || "").attr("maxlength", remo ? 127 : 128);
    $("#remoteUri").val(r.uri_field || "").attr("maxlength", remo ? 127 : 160);
    $("#remotePort").val(r.server_port || "");
    $("#remoteUriLabel").text(remo ? ti("remote_server_path", "服务器路径") : ti("remote_uri_field", "服务器地址"));
    var srvRows = document.getElementById("remoteSrvRows");
    if (srvRows) { srvRows.style.display = (qrzl || alk) ? "none" : ""; }
    renderQrzl(r, qrzl);
    renderAlk(r, alk);
    if (state === "running") {
      $("#remoteState").text(ti("remote_running", "运行中") + "|PID " + (r.pid || 0)).css("color", "#9b3d2e");
    } else if (state === "starting") {
      $("#remoteState").text(ti("remote_starting", "启动中")).css("color", "#b06a1b");
    } else {
      $("#remoteState").text(ti("remote_stopped", "未运行")).css("color", "#3f6b32");
    }
    if (r.ps) {
      $("#remotePs").text(r.ps).show();
    } else {
      $("#remotePs").text("").hide();
    }
    if (state === "running" || state === "starting") {
      $("#remoteLog").text(r.log ? r.log : ti("remote_log_empty", "暂无输出"));
      $("#remoteLogRow").show();
    } else {
      $("#remoteLog").text("");
      $("#remoteLogRow").hide();
    }
    $("#remoteNoteSzxf").text(ti("remote_note", "保存后立即启动或停止远控程序，并写入设备配置；重启后仍按“是否启用”自动运行。\n\n• 启用：连接下方填写的远控服务器。\n• 禁用：立即停止远控程序。\n\n注意：连接外部服务器存在安全与隐私风险，服务方可能下发限速指令、远程命令，甚至获取位置信息（把随身 WiFi 变成定位器）。请仅使用可信服务器。")).toggle(!remo && !qrzl && !alk);
    $("#remoteNoteRemo").text(ti("remote_note_remo", "保存后写入设备配置并持久化，重启后生效。\n\n• 启用：设备按下方填写的服务器信息连接 DM 服务器。\n• 禁用：停止 DM 上报；晚期固件还会阻止其回退到内置服务器。\n• 服务器域名 / 路径 / 端口可留空，修改后请重启设备生效。\n\n注意：连接外部服务器存在安全与隐私风险，服务方可能下发限速指令、远程命令，甚至获取位置信息。请仅使用可信服务器。")).toggle(remo);
    $("#remoteNoteQrzl").text(ti("remote_note_qrzl", "保存后写入 QRZL 云控程序（qrzl_app 普通 / qrzl_vsim 云卡）读取的 NV 并立即重启该程序；重启设备后仍按“是否启用”运行。\n\n• 是否启用：启用时启动 QRZL 云控程序；禁用时立即结束该程序，并在开机 15 秒后查杀原厂启动的进程（仅管控 qrzl_app / qrzl_vsim，不改动 jh_* 等其他组件）。\n• 字段为本机 QRZL 参数模板中的 qrzl_* NV 键与当前 qrzl_app/qrzl_vsim 二进制实际引用键的并集：云控协议（NONE / MQTT / HTTP / XUNYOU_MQTT / XLX / HMM_MQTT / QC_HTTP_POST / CS_HTTP）、上报类型（QICHENG / XUNJI / MY / LD / JIULING / XINPU / XUNYOU）、HTTP 地址 / 请求间隔 / CS 结果地址、MQTT 类型（MQTT_TYPE_1 / KY / XUNYOU）/ 服务器 / 用户名 / 密码、云卡平台服务器 / 端口、二次认证 / 断网 / 自动切频 / 限速 / OTA 检测地址。\n• 不同变种实现不同：MZ805 qrzl_app 只区分 空或 NONE（不启动业务云控线程）与其它值（启动新讯 MQTT 线程），不读取上报类型 / HTTP / MQTT 等键；DZ801/mz804-honyu 等 qrzl_app 按协议值选择 HTTP / MQTT / XLX / HMM_MQTT / QC_HTTP_POST / CS_HTTP 与上报类型；MZ804 qrzl_vsim 使用云卡平台服务器 / 端口。\n• 设备控制地址 devcontrol.szqrzl.com 固定写在程序中，无法通过 NV 修改；云控协议 NONE 仅关闭业务云控线程，设备控制线程仍会运行。\n\n注意：云控服务方可下发限速、断网、二次认证、OTA 升级或关机等指令，存在安全与隐私风险，请谨慎配置。")).toggle(qrzl);
    $("#remoteNoteAlk").text(ti("remote_note_alk", "保存后写入 ALK 云控程序（iccid_check）读取的 NV 并立即重启该程序；重启设备后仍按“是否启用”运行。\n\n• 是否启用：启用时启动 iccid_check；禁用时立即结束该程序，并在开机 5 秒后查杀原厂 /etc/rc 启动的进程（仅管控 iccid_check）。\n• NV 配置型（如 MZ803 v2.1）：读取 ro 分区键 alk_serverhost（服务器域名）、alk_serverport（HTTP 端口）、alk_servertport（模板保留 TCP 端口）、alk_serverpath1..9（接口路径；当前程序使用 1 配置获取 findConfig、2 设备状态 deviceState、3 设备信息上报 uploadDeviceInfo、4 流量上报 flowUpload）。保存时通过 NV 服务直接写入 ro 分区并提交。\n• 硬编码型（如 MZ803 V3.0-YT-135）：服务器地址与 Basic 认证信息写死在 iccid_check 中（上方显示从程序提取的固定地址），无法通过 NV 修改，仅支持启用 / 禁用。\n• 两种变种开机时都受 ro 键 factory_flag（不能为 0）与 test_flag（不能为 1）门控，本页不会修改这两个键。\n\n注意：ALK 云控服务方可下发 SIM 切卡、限速、WiFi 修改、强制重启 / 恢复出厂等指令（视变种而定），存在安全与隐私风险，请仅使用可信服务器。")).toggle(alk);
    scheduleStartPoll(state);
  }

  function refresh(showOk) {
    if (showOk !== false) { showMsg(ti("remote_loading", "正在读取..."), true); }
    api("/remote/status").done(function (r) {
      if (r && r.result === "success") {
        render(r);
        if (r.mode === "remo" && r.mqtt) {
          refreshMqtt(false);
        } else {
          var sec = document.getElementById("mqttSection");
          if (sec) { sec.style.display = "none"; }
        }
        if (r.mode === "remo" && r.auth) {
          refreshAuth(false);
        } else {
          var asec = document.getElementById("authSection");
          if (asec) { asec.style.display = "none"; }
        }
        if (showOk !== false) { showMsg(ti("remote_read_ok", "读取成功"), true); }
      } else {
        stopStartTimer();
        showMsg(errorText(r), false);
      }
    }).fail(function () {
      stopStartTimer();
      showMsg(ti("remote_fail", "操作失败"), false);
    });
  }

  function saveQrzl(enabled) {
    var c = curCaps || {};
    var data = { enabled: enabled };
    var iv = $.trim($("#qrInterval").val());
    var vp = $.trim($("#qrVsimPort").val());
    var ld = $.trim($("#qrLimitDown").val());
    var lu = $.trim($("#qrLimitUp").val());
    if (c.http_interval && iv && !/^[0-9]{1,9}$/.test(iv)) {
      showMsg(ti("remote_qrzl_invalid_interval", "请求间隔必须为数字"), false); return;
    }
    if (c.vsim && vp && (!/^[0-9]{1,5}$/.test(vp) || parseInt(vp, 10) < 1 || parseInt(vp, 10) > 65535)) {
      showMsg(ti("remote_invalid_port", "端口必须为 1-65535 的数字"), false); return;
    }
    if (c.limit && ((ld && !/^[0-9]{1,9}$/.test(ld)) || (lu && !/^[0-9]{1,9}$/.test(lu)))) {
      showMsg(ti("remote_qrzl_invalid_speed", "限速必须为数字"), false); return;
    }
    function add(key, cap, id) {
      if (!cap) { return; }
      var el = document.getElementById(id);
      if (el) { data[key] = $.trim(el.value); }
    }
    add("protocol_type", c.proto, "qrProto");
    add("http_request_type", c.http_type, "qrHttpType");
    add("http_path", c.http_path, "qrHttpPath");
    add("request_interval", c.http_interval, "qrInterval");
    add("http_cs_result_path", c.http_cs, "qrHttpCs");
    add("mqtt_type", c.mqtt_type, "qrMqttType");
    add("mqtt_server", c.mqtt_srv, "qrMqttServer");
    add("mqtt_username", c.mqtt_srv, "qrMqttUser");
    add("mqtt_password", c.mqtt_srv, "qrMqttPass");
    add("vsim_cloud_ip", c.vsim, "qrVsimIp");
    add("vsim_cloud_port", c.vsim, "qrVsimPort");
    add("authentic_switch", c.auth, "qrAuth");
    add("user_net_disconnect", c.disconn, "qrDisconn");
    add("lte_band_auto_switch", c.band, "qrBand");
    add("limit_down_speed", c.limit, "qrLimitDown");
    add("limit_up_speed", c.limit, "qrLimitUp");
    add("ota_check_url", c.ota_url, "qrOtaUrl");
    showMsg(ti("remote_saving", "正在保存..."), true);
    $("#btnRemoteSave").prop("disabled", true);
    api("/remote/set", data).done(function (r) {
      if (r && r.result === "success") {
        showMsg(ti("remote_saved", "保存成功"), true);
        refresh(false);
      } else {
        showMsg(errorText(r), false);
      }
    }).fail(function () {
      showMsg(ti("remote_fail", "操作失败"), false);
    }).always(function () {
      $("#btnRemoteSave").prop("disabled", false);
    });
  }

  function saveAlk(enabled) {
    var c = curCaps || {};
    var data = { enabled: enabled };
    function val(id) {
      var el = document.getElementById(id);
      return el ? $.trim(el.value) : "";
    }
    function badPort(v) {
      return !!v && (!/^[0-9]{1,5}$/.test(v) || parseInt(v, 10) < 1 || parseInt(v, 10) > 65535);
    }
    var host = val("alkHost");
    if (c.serverhost && host && !/^[A-Za-z0-9._-]{1,63}$/.test(host)) {
      showMsg(ti("remote_alk_invalid_host", "服务器域名仅支持字母、数字、点、横线与下划线，最长 63 字符"), false); return;
    }
    if (c.serverport && badPort(val("alkPort"))) { showMsg(ti("remote_invalid_port", "端口必须为 1-65535 的数字"), false); return; }
    if (c.servertport && badPort(val("alkTport"))) { showMsg(ti("remote_invalid_port", "端口必须为 1-65535 的数字"), false); return; }
    if (c.serverhost) { data.serverhost = host; }
    if (c.serverport) { data.serverport = val("alkPort"); }
    if (c.servertport) { data.servertport = val("alkTport"); }
    for (var i = 1; i <= 9; i++) {
      if (!c["serverpath" + i]) { continue; }
      var pv = val("alkPath" + i);
      if (pv && (pv.length > 63 || /\s/.test(pv) || pv.charAt(0) !== "/")) {
        showMsg(ti("remote_alk_invalid_path", "接口路径必须以 / 开头，不能包含空格，最长 63 字符"), false); return;
      }
      data["serverpath" + i] = pv;
    }
    showMsg(ti("remote_saving", "正在保存..."), true);
    $("#btnRemoteSave").prop("disabled", true);
    api("/remote/set", data).done(function (r) {
      if (r && r.result === "success") {
        showMsg(ti("remote_saved", "保存成功"), true);
        refresh(false);
      } else {
        showMsg(errorText(r), false);
      }
    }).fail(function () {
      showMsg(ti("remote_fail", "操作失败"), false);
    }).always(function () {
      $("#btnRemoteSave").prop("disabled", false);
    });
  }

  function save() {
    var enabled = $("#remoteEnabled").val() === "1" ? "1" : "0";
    if (curMode === "qrzl") { saveQrzl(enabled); return; }
    if (curMode === "alk") { saveAlk(enabled); return; }
    var name = $.trim($("#remoteName").val());
    var uri = $.trim($("#remoteUri").val());
    var port = $.trim($("#remotePort").val());
    if (!name && curMode !== "remo") { showMsg(ti("remote_invalid_name", "请输入服务器域名"), false); return; }
    if (!uri && curMode !== "remo") { showMsg(ti("remote_invalid_uri", "请输入服务器地址"), false); return; }
    if (port) {
      if (!/^[0-9]{1,5}$/.test(port) || parseInt(port, 10) < 1 || parseInt(port, 10) > 65535) {
        showMsg(ti("remote_invalid_port", "端口必须为 1-65535 的数字"), false); return;
      }
    } else if (curMode !== "remo") {
      showMsg(ti("remote_invalid_port", "端口必须为 1-65535 的数字"), false); return;
    }
    showMsg(ti("remote_saving", "正在保存..."), true);
    $("#btnRemoteSave").prop("disabled", true);
    api("/remote/set", { enabled: enabled, server_name: name, uri_field: uri, server_port: port }).done(function (r) {
      if (r && r.result === "success") {
        showMsg(ti("remote_saved", "保存成功"), true);
        refresh(false);
      } else {
        showMsg(errorText(r), false);
      }
    }).fail(function () {
      showMsg(ti("remote_fail", "操作失败"), false);
    }).always(function () {
      $("#btnRemoteSave").prop("disabled", false);
    });
  }

  function validTable(v) {
    if (!v || v.length > 127) { return false; }
    var parts = v.split(",");
    for (var i = 0; i < parts.length; i++) {
      if (!/^[0-9]{1,2}$/.test(parts[i])) { return false; }
      var n = parseInt(parts[i], 10);
      if (n < 1 || n > 45) { return false; }
    }
    return true;
  }

  function renderMqtt(m) {
    var sec = document.getElementById("mqttSection");
    if (!sec) { return; }
    if (!m || !m.available) { sec.style.display = "none"; return; }
    sec.style.display = "";
    var st = m.state || "stopped";
    $("#mqttProgram").text(ti("remote_mqtt_prog_ok", "MQTT 客户端可用") + (m.client ? "（" + m.client + "）" : "")).css("color", "#3f6b32");
    $("#mqttEnabled").val(m.enabled ? "1" : "0");
    $("#mqttHost").val(m.host || "");
    $("#mqttPort").val(m.port || "");
    $("#mqttUser").val(m.username || "");
    $("#mqttPass").val(m.password || "");
    $("#mqttReport").val(m.report_time || "");
    $("#mqttTableFirst").val(m.table_first || "");
    $("#mqttTableLoop").val(m.table_loop || "");
    if (st === "running") {
      $("#mqttState").text(ti("remote_running", "运行中") + "|PID " + (m.pid || 0)).css("color", "#9b3d2e");
    } else {
      $("#mqttState").text(ti("remote_stopped", "未运行")).css("color", "#3f6b32");
    }
    if (m.ps) {
      $("#mqttPs").text(m.ps).show();
    } else {
      $("#mqttPs").text("").hide();
    }
    if (st === "running") {
      $("#mqttLog").text(m.log ? m.log : ti("remote_log_empty", "暂无输出"));
      $("#mqttLogRow").show();
    } else {
      $("#mqttLog").text("");
      $("#mqttLogRow").hide();
    }
    $("#remoteNoteMqtt").text(ti("remote_note_mqtt", "保存后写入设备配置，并立即重启 MQTT 客户端（重启设备后仍保留）。\n\n• 启用：客户端连接下方填写的 MQTT 服务器并定期上报。\n• 禁用：立即停止客户端，开机后也不会运行。\n• 上报间隔单位为秒；上报表为 1-45 的编号，用英文逗号分隔。\n\n注意：MQTT 服务器可下发限速、短信、VPN、白名单、重启/关机、恢复出厂等远程指令，存在安全与隐私风险，请仅使用可信服务器。"));
  }

  function refreshMqtt(showOk) {
    if (!document.getElementById("mqttSection")) { return; }
    if (showOk !== false) { showMqttMsg(ti("remote_loading", "正在读取..."), true); }
    api("/remote/mqtt/status").done(function (m) {
      if (m && m.result === "success") {
        if (m.available) {
          renderMqtt(m);
          if (showOk !== false) { showMqttMsg(ti("remote_read_ok", "读取成功"), true); }
        } else {
          var sec = document.getElementById("mqttSection");
          if (sec) { sec.style.display = "none"; }
          if (showOk !== false) { showMqttMsg(errorText({ error: "not_supported" }), false); }
        }
      } else {
        showMqttMsg(errorText(m), false);
      }
    }).fail(function () {
      showMqttMsg(ti("remote_fail", "操作失败"), false);
    });
  }

  function saveMqtt() {
    var enabled = $("#mqttEnabled").val() === "1" ? "1" : "0";
    var host = $.trim($("#mqttHost").val());
    var port = $.trim($("#mqttPort").val());
    var user = $.trim($("#mqttUser").val());
    var pass = $.trim($("#mqttPass").val());
    var report = $.trim($("#mqttReport").val());
    var tfirst = $.trim($("#mqttTableFirst").val());
    var tloop = $.trim($("#mqttTableLoop").val());
    if (!host || host.length > 63 || /\s/.test(host)) { showMqttMsg(ti("remote_invalid_name", "请输入服务器域名"), false); return; }
    if (!/^[0-9]{1,5}$/.test(port) || parseInt(port, 10) < 1 || parseInt(port, 10) > 65535) {
      showMqttMsg(ti("remote_invalid_port", "端口必须为 1-65535 的数字"), false); return;
    }
    if (!user || user.length > 63 || /\s/.test(user)) { showMqttMsg(ti("remote_invalid_username", "请输入用户名"), false); return; }
    if (!pass || pass.length > 255 || /\s/.test(pass)) { showMqttMsg(ti("remote_invalid_password", "请输入密码"), false); return; }
    if (!/^[0-9]{1,8}$/.test(report) || parseInt(report, 10) < 10 || parseInt(report, 10) > 29999999) {
      showMqttMsg(ti("remote_invalid_report_time", "上报间隔必须为 10-29999999 之间的数字"), false); return;
    }
    if (!validTable(tfirst) || !validTable(tloop)) {
      showMqttMsg(ti("remote_invalid_table", "上报表必须为 1-45 的逗号分隔数字，最长 127 字符"), false); return;
    }
    showMqttMsg(ti("remote_saving", "正在保存..."), true);
    $("#btnMqttSave").prop("disabled", true);
    api("/remote/mqtt/set", {
      enabled: enabled, server_name: host, server_port: port,
      username: user, password: pass, report_time: report,
      table_first: tfirst, table_loop: tloop
    }).done(function (r) {
      if (r && r.result === "success") {
        showMqttMsg(ti("remote_saved", "保存成功"), true);
        refreshMqtt(false);
      } else {
        showMqttMsg(errorText(r), false);
      }
    }).fail(function () {
      showMqttMsg(ti("remote_fail", "操作失败"), false);
    }).always(function () {
      $("#btnMqttSave").prop("disabled", false);
    });
  }

  function showAuthMsg(text, ok) {
    $("#authMsg").text(text || "").css("color", ok ? "#3f6b32" : "#9b3d2e");
  }

  function validAuthWhitelist(v) {
    if (!v) { return true; }
    if (v.length > 799) { return false; }
    var parts = v.split(";");
    for (var i = 0; i < parts.length; i++) {
      if (!/^[0-9A-Fa-f]{2}([:-])[0-9A-Fa-f]{2}(\1[0-9A-Fa-f]{2}){4}$/.test(parts[i])) { return false; }
    }
    return true;
  }

  function renderAuth(m) {
    var sec = document.getElementById("authSection");
    if (!sec) { return; }
    if (!m || !m.available) { sec.style.display = "none"; return; }
    sec.style.display = "";
    var st = m.state || "stopped";
    $("#authProgram").text(ti("remote_auth_prog_ok", "二次认证客户端可用") + (m.client ? "（" + m.client + "）" : "")).css("color", "#3f6b32");
    $("#authEnabled").val(m.enabled ? "1" : "0");
    $("#authHost").val(m.host || "");
    $("#authPath").val(m.path || "");
    $("#authWhitelist").val(m.whitelist || "");
    $("#authWhitelistKey").text(m.whitelist_key ? "NV: " + m.whitelist_key + (m.slot ? "（remo_uicc_sim=" + m.slot + "）" : "") : "");
    if (st === "running") {
      $("#authState").text(ti("remote_running", "运行中") + "|PID " + (m.pid || 0)).css("color", "#9b3d2e");
    } else {
      $("#authState").text(ti("remote_stopped", "未运行")).css("color", "#3f6b32");
    }
    if (m.ps) {
      $("#authPs").text(m.ps).show();
    } else {
      $("#authPs").text("").hide();
    }
    if (m.local_switch === "1") {
      $("#authEnforce").text(ti("remote_auth_enforce_on", "已开启（白名单外的终端会被拦截）")).css("color", "#9b3d2e");
    } else {
      $("#authEnforce").text(ti("remote_auth_enforce_off", "未开启（终端可正常上网）")).css("color", "#3f6b32");
    }
    if (st === "running") {
      $("#authLog").text(m.log ? m.log : ti("remote_log_empty", "暂无输出"));
      $("#authLogRow").show();
    } else {
      $("#authLog").text("");
      $("#authLogRow").hide();
    }
    $("#remoteNoteAuth").text(ti("remote_note_auth", "保存后写入设备配置，并立即重启二次认证程序（重启设备后仍保留）。\n\n• 启用：未认证的终端需在认证页面完成短信认证后才能上网。\n• 禁用：立即停止认证程序，所有终端可正常上网。\n• 认证服务器地址为 http://服务器/路径；白名单填写可直接上网的 MAC 地址，多个地址用分号分隔（如 AA-BB-CC-DD-EE-FF）。\n\n注意：二次认证会连接外部服务器，并可能拦截未认证终端的网络访问，请谨慎配置。"));
  }

  function refreshAuth(showOk) {
    if (!document.getElementById("authSection")) { return; }
    if (showOk !== false) { showAuthMsg(ti("remote_loading", "正在读取..."), true); }
    api("/remote/auth/status").done(function (m) {
      if (m && m.result === "success") {
        if (m.available) {
          renderAuth(m);
          if (showOk !== false) { showAuthMsg(ti("remote_read_ok", "读取成功"), true); }
        } else {
          var sec = document.getElementById("authSection");
          if (sec) { sec.style.display = "none"; }
          if (showOk !== false) { showAuthMsg(errorText({ error: "not_supported" }), false); }
        }
      } else {
        showAuthMsg(errorText(m), false);
      }
    }).fail(function () {
      showAuthMsg(ti("remote_fail", "操作失败"), false);
    });
  }

  function saveAuth() {
    var enabled = $("#authEnabled").val() === "1" ? "1" : "0";
    var host = $.trim($("#authHost").val());
    var path = $.trim($("#authPath").val());
    var whitelist = $.trim($("#authWhitelist").val());
    if (!host || host.length > 127 || /\s/.test(host) || host.indexOf("/") >= 0) { showAuthMsg(ti("remote_invalid_name", "请输入服务器域名"), false); return; }
    if (!path || path.length > 127 || /\s/.test(path) || path.charAt(0) !== "/") { showAuthMsg(ti("remote_invalid_uri", "请输入服务器地址"), false); return; }
    if (!validAuthWhitelist(whitelist)) { showAuthMsg(ti("remote_invalid_whitelist", "白名单必须为空或以分号分隔的 MAC 地址（如 AA-BB-CC-DD-EE-FF）"), false); return; }
    showAuthMsg(ti("remote_saving", "正在保存..."), true);
    $("#btnAuthSave").prop("disabled", true);
    api("/remote/auth/set", { enabled: enabled, server_name: host, uri_field: path, whitelist: whitelist }).done(function (r) {
      if (r && r.result === "success") {
        showAuthMsg(ti("remote_saved", "保存成功"), true);
        refreshAuth(false);
      } else {
        showAuthMsg(errorText(r), false);
      }
    }).fail(function () {
      showAuthMsg(ti("remote_fail", "操作失败"), false);
    }).always(function () {
      $("#btnAuthSave").prop("disabled", false);
    });
  }

  return {
    init: function () {
      stopStartTimer();
      if (window.Z39EXT && window.Z39EXT.ensureI18n) { window.Z39EXT.ensureI18n(); }
      var container = document.getElementById("container");
      if (container) {
        ko.cleanNode(container);
        ko.applyBindings(new RemoteViewModel(), container);
      }
      $("#btnRemoteRefresh").off("click.remote").on("click.remote", function () { refresh(true); });
      $("#btnRemoteSave").off("click.remote").on("click.remote", save);
      $("#btnMqttRefresh").off("click.mqtt").on("click.mqtt", function () { refreshMqtt(true); });
      $("#btnMqttSave").off("click.mqtt").on("click.mqtt", saveMqtt);
      $("#btnAuthRefresh").off("click.auth").on("click.auth", function () { refreshAuth(true); });
      $("#btnAuthSave").off("click.auth").on("click.auth", saveAuth);
      refresh(true);
    }
  };
});
