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

  function errorText(r) {
    var code = r && r.error ? String(r.error) : "";
    if (code === "not_login") { return ti("remote_not_login", "登录状态失效，请重新登录"); }
    if (code === "invalid_server_name") { return ti("remote_invalid_name", "请输入服务器域名"); }
    if (code === "invalid_uri") { return ti("remote_invalid_uri", "请输入服务器地址"); }
    if (code === "invalid_port") { return ti("remote_invalid_port", "端口必须为 1-65535 的数字"); }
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
      refresh(true);
    }
  };
});
