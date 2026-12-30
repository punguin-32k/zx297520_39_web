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
    curMode = r.mode ? String(r.mode) : "";
    var gen = r.gen ? String(r.gen).toLowerCase() : "";
    var genLabel = gen === "a" ? ti("remote_gen_a", "早期 REMO-A")
      : (gen === "b" ? ti("remote_gen_b", "中期 REMO-B")
      : (gen === "c" ? ti("remote_gen_c", "晚期 REMO-C") : ""));
    var dmTitle = document.getElementById("remoteDmTitle");
    if (dmTitle) {
      if (remo) {
        dmTitle.setAttribute("data-trans", "remote_dm_config");
        dmTitle.textContent = ti("remote_dm_config", "DM连接配置");
      } else {
        dmTitle.setAttribute("data-trans", "remote_config");
        dmTitle.textContent = ti("remote_config", "远控配置");
      }
    }
    if (r.available) {
      $("#remoteProgram").text(remo ? ti("remote_prog_remo", "DM 服务可用") + (genLabel ? "（" + genLabel + "）" : "") : ti("remote_prog_ok", "远控程序可用，当前远控受到支持")).css("color", "#3f6b32");
    } else {
      $("#remoteProgram").text(remo ? ti("remote_prog_remo_missing", "未找到 DM 服务程序，当前固件不支持 DM") : ti("remote_prog_missing", "远控文件不存在")).css("color", "#9b3d2e");
    }
    $("#remoteEnabled").val(r.enabled ? "1" : "0");
    $("#remoteName").val(r.server_name || "").attr("maxlength", remo ? 127 : 128);
    $("#remoteUri").val(r.uri_field || "").attr("maxlength", remo ? 127 : 160);
    $("#remotePort").val(r.server_port || "");
    $("#remoteUriLabel").text(remo ? ti("remote_server_path", "服务器路径") : ti("remote_uri_field", "服务器地址"));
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
    $("#remoteLog").text(r.log ? r.log : ti("remote_log_empty", "暂无输出"));
    $("#remoteLogRow").show();
    $("#remoteNoteSzxf").text(ti("remote_note", "保存后写入 NV，并立即启动或停止远程控制程序（/bin/terminal_mgmt），同时展示其运行输出；重启后仍按“是否启用”自动启动。注意：设备连接外部服务器存在安全与隐私风险——服务方可能下发自定义限速指令、远程 shell，甚至获取位置信息（把随身 WiFi 变成定位器），请仅连接可信服务器并谨慎启用。")).toggle(!remo);
    $("#remoteNoteRemo").text(ti("remote_note_remo", "保存后写入 NV 并持久化，重启后生效；早期（REMO-A，zte_ufi）与中期（REMO-B，zte_mifi + remo_fota_se）同步设置 remo_dm_switch / remo_dm_main_enable / host / path / port；晚期（REMO-C，zte_mifi + guanghetong_ftse）忽略 remo_dm_switch，禁用时写入 remo_dm_disable=1 阻断上报（无外部启动项时同时跳过内置 DM 线程），并在三项均非空时写入由 host/path/port 计算的 zte_wifi_pwd 校验值（否则固件会回退内置服务器）。运行状态下方的运行日志为 /proc 快照（进程 cmdline/status/wchan/线程与 /proc/sysvipc/msg 队列信息）。注意：设备连接外部服务器存在安全与隐私风险——服务方可能下发自定义限速指令、远程 shell，甚至获取位置信息（把随身 WiFi 变成定位器），请仅连接可信服务器并谨慎启用。")).toggle(remo);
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

  function save() {
    var enabled = $("#remoteEnabled").val() === "1" ? "1" : "0";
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
    $("#mqttLog").text(m.log ? m.log : ti("remote_log_empty", "暂无输出"));
    $("#remoteNoteMqtt").text(ti("remote_note_mqtt", "保存后写入 NV（remo_mqtt_request_host / port / username / password / report_time / table_first / table_loop）并持久化；MQTT 客户端只在启动时读取 NV，保存后由 z39webd 重启客户端使配置生效。该系列固件的 /etc/rc 会无条件启动 /bin/remo_mqtt_dev（把 remo_mqtt_dev_enable / remo_mqtt_enable 写成 1 时 rc 会检查 /mnt/userdata/bin 下的同名文件，缺失会复位该键并重启设备，因此不使用这两个键作为开关）；禁用由 z39webd 结束客户端进程并在开机后阻止其运行。运行日志为 /proc 快照（进程 cmdline/status/wchan/线程/fd 与 /proc/net/tcp 对应端口连接、/dev/logcat_printf 日志设备）。注意：MQTT 通道可被服务端用于下发限速、短信、VPN、白名单、重启/关机、恢复出厂等远程指令，存在安全与隐私风险，请仅连接可信服务器并谨慎启用。"));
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
    $("#authLog").text(m.log ? m.log : ti("remote_log_empty", "暂无输出"));
    $("#remoteNoteAuth").text(ti("remote_note_auth", "保存后写入 NV（xinxun_auth_switch / auth_custom_host / auth_custom_path / auth_whitelist<卡槽>）并持久化；xinxun_auth 仅在启动时读取 NV，保存后由 z39webd 结束并重新拉起客户端使配置生效。原厂 /etc/rc 会无条件启动 /bin/xinxun_auth（把 xinxun_auth_enable 写成 1 时 rc 会检查 /mnt/userdata/bin/xinxun_auth，缺失会复位该键并重启设备，因此不使用该键作为开关）；禁用时写入 xinxun_auth_switch=0、auth_local_switch=0，清除本客户端插入的 MAC DROP 规则并立即结束进程（重启后原厂 rc 虽会拉起，但客户端读到 switch=0 会自行退出）。白名单键按当前 SIM 卡槽 remo_uicc_sim 选择（当前为 auth_whitelist<槽位>），内容为分号分隔的 MAC 地址；客户端取得 token 后会把 auth_local_switch 置 1，并用 iptables/ip6tables 对白名单外的终端插入 DROP 规则拦截上网。运行日志为 /proc 快照（进程/fd、认证状态 NV、当前 MAC DROP 规则）。注意：认证服务器走 HTTP http://<host><path>，可能连接外部服务器并拦截终端网络，存在安全与隐私风险，请谨慎配置。"));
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
