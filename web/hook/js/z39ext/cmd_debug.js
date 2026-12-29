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

  function CmdDebugViewModel() {
    this.hasUpdateCheck = set.HAS_UPDATE_CHECK;
    this.hasUssd = set.HAS_USSD;
    this.hasDdns = set.DDNS_SUPPORT;
    this.isDataCard = set.PRODUCT_TYPE === "DATACARD";
  }

  var AT_FAVORITE = ["AT+CGEQOSRDP=1", "AT+BOARDNUM?", "AT+ZCARDSWITCH?"];
  var AT_QUICK = [
    "AT+CFUN?", "AT+CSQ", "AT+CEREG?", "AT+CGREG?", "AT+COPS?", "AT+CGDCONT?",
    "AT+CIMI", "AT+CPIN?", "AT+CGMR", "AT+ZEMSCI?", "AT+ZLTELC?", "AT+ZLTEBAND?", "AT+ZBAND?"
  ];
  /* ZTE extension commands discovered in libatext.so (ate_req_rcv_act table) */
  var AT_EXT = [
    "AT+ZFLAG?", "AT+PLATFORM?", "AT+READIMEI?", "AT+SSID?", "AT+WIFIKEY?", "AT+USBMAC?",
    "AT+BATDET?", "AT+PHONEMODE?", "AT+ZMODE?", "AT+ZLANENABLE?", "AT+WDT?",
    "AT+WDTP?", "AT+ZCATMODE?", "AT+GPIO_DETECT?", "AT+IPR?"
  ];
  var SHELL_QUICK = [
    "date", "free", "df -h", "ps", "ifconfig", "route", "ip route", "ip addr show",
    "netstat -ltn", "cat /proc/uptime", "cat /proc/meminfo | head -5"
  ];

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
    var el = $("#cmdMsg");
    el.text(text || "");
    el.css("color", ok ? "#3f6b32" : "#9b3d2e");
  }

  function escAttr(s) {
    return String(s).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;");
  }

  function errorText(r) {
    var code = r && r.error ? String(r.error) : "";
    if (code === "not_login") { return ti("baseband_not_login", "登录状态失效，请重新登录"); }
    if (code === "invalid_cmd") { return ti("cmd_debug_empty_cmd", "请输入命令"); }
    if (code === "invalid_at_cmd") { return ti("cmd_debug_invalid_at", "请输入以 AT 开头的命令"); }
    if (code === "cmd_too_long") { return ti("cmd_debug_too_long", "命令过长"); }
    return ti("cmd_debug_fail", "执行失败");
  }

  function api(path, data) {
    return $.ajax({
      url: apiBase() + path,
      type: "POST",
      data: data,
      dataType: "json",
      cache: false,
      timeout: 30000
    });
  }

  function currentMode() {
    return $("#cmdMode").val() === "shell" ? "shell" : "at";
  }

  function quickGroupHtml(list) {
    var html = ['<div class="cmd-quick-line" style="line-height:normal;">'];
    for (var i = 0; i < list.length; i++) {
      var t = escAttr(list[i]);
      html.push('<input type="button" class="btn btn-default cmd-quick" data-cmd="' + t + '" value="' + t + '" style="margin:0 8px 8px 0;padding:3px 8px;font-size:12px;"/>');
    }
    html.push("</div>");
    return html.join("");
  }

  function renderQuick() {
    if (currentMode() === "at") {
      $("#cmdQuickList").html(quickGroupHtml(AT_FAVORITE) + quickGroupHtml(AT_QUICK));
      $("#cmdExclusiveList").html(quickGroupHtml(AT_EXT));
      $("#cmdExclusiveRow").show();
    } else {
      $("#cmdQuickList").html(quickGroupHtml(SHELL_QUICK));
      $("#cmdExclusiveList").empty();
      $("#cmdExclusiveRow").hide();
    }
  }

  function syncMode() {
    renderQuick();
  }

  function appendOutput(mode, cmd, r) {
    var out = String(r && r.output != null ? r.output : "");
    out = out.replace(/\r\n/g, "\n").replace(/\r/g, "\n").replace(/\n+$/, "");
    var block = "> " + cmd + "\n";
    if (out) { block += out + "\n"; }
    if (r && r.timeout) { block += "[" + ti("cmd_debug_timeout", "执行超时，已终止") + "]\n"; }
    if (r && r.truncated) { block += "[" + ti("cmd_debug_truncated", "输出过长，已截断") + "]\n"; }
    block += "\n";
    var el = document.getElementById("cmdOutput");
    if (!el) { return; }
    el.value += block;
    el.scrollTop = el.scrollHeight;
  }

  function execCmd() {
    var mode = currentMode();
    var cmd = $.trim($("#cmdInput").val());
    if (!cmd) {
      showMsg(ti("cmd_debug_empty_cmd", "请输入命令"), false);
      return;
    }
    if (mode === "at") {
      if (!/^at/i.test(cmd) || /[\r\n]/.test(cmd)) {
        showMsg(ti("cmd_debug_invalid_at", "请输入以 AT 开头的命令"), false);
        return;
      }
      if (cmd.length > 60) {
        showMsg(ti("cmd_debug_too_long", "命令过长"), false);
        return;
      }
    } else if (cmd.length > 1024) {
      showMsg(ti("cmd_debug_too_long", "命令过长"), false);
      return;
    }
    showMsg(ti("cmd_debug_running", "正在执行..."), true);
    $("#btnCmdExec").prop("disabled", true);
    api(mode === "at" ? "/debug/at" : "/debug/shell", { cmd: cmd }).done(function (r) {
      if (r && r.result === "success") {
        appendOutput(mode, cmd, r);
        showMsg(ti("cmd_debug_done", "执行完成"), true);
      } else {
        showMsg(errorText(r), false);
      }
    }).fail(function () {
      showMsg(ti("cmd_debug_fail", "执行失败"), false);
    }).always(function () {
      $("#btnCmdExec").prop("disabled", false);
    });
  }

  function clearOutput() {
    var el = document.getElementById("cmdOutput");
    if (el) { el.value = ""; }
    $("#cmdMsg").text("");
  }

  return {
    init: function () {
      if (window.Z39EXT && window.Z39EXT.ensureI18n) { window.Z39EXT.ensureI18n(); }
      var container = document.getElementById("container");
      if (container) {
        ko.cleanNode(container);
        ko.applyBindings(new CmdDebugViewModel(), container);
      }
      $("#cmdMode").off("change.cmddebug").on("change.cmddebug", syncMode);
      $("#cmdQuickList, #cmdExclusiveList").off("click.cmddebug").on("click.cmddebug", ".cmd-quick", function () {
        $("#cmdInput").val($(this).attr("data-cmd") || "").focus();
      });
      $("#btnCmdExec").off("click.cmddebug").on("click.cmddebug", execCmd);
      $("#btnCmdClear").off("click.cmddebug").on("click.cmddebug", clearOutput);
      syncMode();
    }
  };
});
