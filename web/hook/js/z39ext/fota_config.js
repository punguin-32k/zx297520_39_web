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

  function FotaViewModel() {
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
    $("#fotaMsg").text(text || "").css("color", ok ? "#3f6b32" : "#9b3d2e");
  }

  function errorText(r) {
    var code = r && r.error ? String(r.error) : "";
    if (code === "not_login") { return ti("remote_not_login", "登录状态失效，请重新登录"); }
    if (code === "invalid_server_name") { return ti("remote_invalid_name", "请输入服务器域名"); }
    if (code === "invalid_port") { return ti("remote_invalid_port", "端口必须为 1-65535 的数字"); }
    if (code === "invalid_auto_update") { return ti("fota_invalid_auto", "自动检测设置无效"); }
    if (code === "invalid_interval_day") { return ti("fota_invalid_interval", "自动检测周期必须为 1-365 的数字"); }
    if (code === "invalid_allow_roaming") { return ti("fota_invalid_roaming", "漫游升级设置无效"); }
    if (code === "not_supported") { return ti("fota_not_supported", "当前设备不支持升级控制"); }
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

  function render(f) {
    if (!f || !f.available) {
      $("#fotaProgram").text(ti("fota_prog_missing", "未找到升级服务程序")).css("color", "#9b3d2e");
      $("#fotaState").text(ti("remote_stopped", "未运行")).css("color", "#3f6b32");
      $("#fotaPs").text("").hide();
      $("#fotaLog").text("");
      $("#fotaLogRow").hide();
      return;
    }
    $("#fotaProgram").text(ti("fota_prog_ok", "升级服务可用") + (f.client ? "（" + f.client + "）" : "")).css("color", "#3f6b32");
    $("#fotaHost").val(f.host || "");
    $("#fotaPort").val(f.port || "");
    $("#fotaAuto").val(f.auto_update === "0" ? "0" : "1");
    $("#fotaInterval").val(f.interval_day || "15");
    $("#fotaRoaming").val(f.allow_roaming === "1" ? "1" : "0");
    $("#fotaVersion").text(f.version || "-");
    var st = f.state || "stopped";
    if (st === "running") {
      $("#fotaState").text(ti("remote_running", "运行中") + "|PID " + (f.pid || 0)).css("color", "#9b3d2e");
    } else {
      $("#fotaState").text(ti("remote_stopped", "未运行")).css("color", "#3f6b32");
    }
    if (f.ps) {
      $("#fotaPs").text(f.ps).show();
    } else {
      $("#fotaPs").text("").hide();
    }
    if (st === "running") {
      $("#fotaLog").text(f.log ? f.log : ti("remote_log_empty", "暂无输出"));
      $("#fotaLogRow").show();
    } else {
      $("#fotaLog").text("");
      $("#fotaLogRow").hide();
    }
    $("#fotaNote").text(ti("fota_note", "保存后写入设备配置；修改升级服务器或端口后需重启设备生效。\n• 自动检测：开启后设备定时检测新版本，关闭后不再自动检测；周期单位为天。\n• 允许漫游时升级：开启后漫游状态下也会检测和下载，可能产生漫游费用。\n\n注意：升级服务会连接服务器并下载安装程序，请仅使用可信服务器。"));
  }

  function refresh(showOk) {
    if (!document.getElementById("fotaForm")) { return; }
    if (showOk !== false) { showMsg(ti("remote_loading", "正在读取..."), true); }
    api("/fota/status").done(function (f) {
      if (f && f.result === "success") {
        render(f);
        if (showOk !== false) {
          if (f.available) { showMsg(ti("remote_read_ok", "读取成功"), true); }
          else { showMsg(errorText({ error: "not_supported" }), false); }
        }
      } else {
        showMsg(errorText(f), false);
      }
    }).fail(function () {
      showMsg(ti("remote_fail", "操作失败"), false);
    });
  }

  function save() {
    var host = $.trim($("#fotaHost").val());
    var port = $.trim($("#fotaPort").val());
    var auto = $("#fotaAuto").val() === "0" ? "0" : "1";
    var interval = $.trim($("#fotaInterval").val());
    var roaming = $("#fotaRoaming").val() === "1" ? "1" : "0";
    if (!host || host.length > 127 || /\s/.test(host) || host.indexOf("/") >= 0) {
      showMsg(ti("remote_invalid_name", "请输入服务器域名"), false); return;
    }
    if (!/^[0-9]{1,5}$/.test(port) || parseInt(port, 10) < 1 || parseInt(port, 10) > 65535) {
      showMsg(ti("remote_invalid_port", "端口必须为 1-65535 的数字"), false); return;
    }
    if (!/^[0-9]{1,3}$/.test(interval) || parseInt(interval, 10) < 1 || parseInt(interval, 10) > 365) {
      showMsg(ti("fota_invalid_interval", "自动检测周期必须为 1-365 的数字"), false); return;
    }
    showMsg(ti("remote_saving", "正在保存..."), true);
    $("#btnFotaSave").prop("disabled", true);
    api("/fota/set", {
      server_name: host, server_port: port,
      auto_update: auto, interval_day: interval, allow_roaming: roaming
    }).done(function (r) {
      if (r && r.result === "success") {
        showMsg(ti("fota_saved_reboot", "保存成功，修改升级服务器或端口后需重启设备生效"), true);
        refresh(false);
      } else {
        showMsg(errorText(r), false);
      }
    }).fail(function () {
      showMsg(ti("remote_fail", "操作失败"), false);
    }).always(function () {
      $("#btnFotaSave").prop("disabled", false);
    });
  }

  return {
    init: function () {
      if (window.Z39EXT && window.Z39EXT.ensureI18n) { window.Z39EXT.ensureI18n(); }
      var container = document.getElementById("container");
      if (container) {
        ko.cleanNode(container);
        ko.applyBindings(new FotaViewModel(), container);
      }
      $("#btnFotaRefresh").off("click.fota").on("click.fota", function () { refresh(true); });
      $("#btnFotaSave").off("click.fota").on("click.fota", save);
      refresh(true);
    }
  };
});
