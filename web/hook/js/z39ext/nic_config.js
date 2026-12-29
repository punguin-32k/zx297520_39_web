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

  function NicConfigViewModel() {
    this.hasUpdateCheck = set.HAS_UPDATE_CHECK;
    this.hasUssd = set.HAS_USSD;
    this.hasDdns = set.DDNS_SUPPORT;
    this.isDataCard = set.PRODUCT_TYPE === "DATACARD";
  }

  var MODE_POLL_MAX = 40;
  var modeLabels = {
    "0": ["nic_mode_user", "用户模式"],
    "1": ["nic_mode_debug", "调试模式"],
    "2": ["nic_mode_factory", "仅 AT 模式"],
    "3": ["nic_mode_amt", "AMT 模式"]
  };
  /* standard functions per mode: selecting a mode updates the checkbox area */
  var MODE_DEFAULT_FUNCS = {
    "0": ["rndis"],
    "1": ["rndis", "diag", "adb", "serial"],
    "2": ["serial", "diag"],
    "3": ["serial", "diag"]
  };
  var modeTimer = null;
  var modeToken = 0;
  var currentMode = "1";
  var currentFuncs = "";
  var currentNet = "rndis";
  var currentNetNv = "select_rndis";
  /* NIC type (network function replacing rndis): label keys and the NV select_type value it
   * writes; ECM has no select_type value in zte_ufi, so it falls back to select_rndis on reboot */
  var netFuncLabels = {
    rndis: ["nic_func_rndis", "网卡（RNDIS）"],
    ecm: ["nic_func_ecm", "网卡（ECM）"],
    mbim: ["nic_func_mbim", "网卡（MBIM）"]
  };
  var NET_NV = { rndis: "select_rndis", ecm: "select_rndis", mbim: "select_mbim" };

  function normalizeNet(v) {
    var s = String(v || "");
    return (s === "rndis" || s === "ecm" || s === "mbim") ? s : "rndis";
  }

  function updateNetLabels() {
    var cur = normalizeNet($("#nicNetType").val());
    var item = netFuncLabels[cur] || netFuncLabels.rndis;
    $("#nicFuncNetLabel").text(ti(item[0], item[1]));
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

  function errorKey(r) {
    var code = r && r.error ? String(r.error) : "";
    if (code === "not_login") { return "baseband_not_login"; }
    if (code === "invalid_net") { return "nic_net_invalid"; }
    return "nic_mode_fail";
  }

  function api(path, data, timeout) {
    return $.ajax({
      url: apiBase() + path,
      type: data ? "POST" : "GET",
      data: data || {},
      dataType: "json",
      cache: false,
      timeout: timeout || 8000
    });
  }

  function modeText(mode) {
    var item = modeLabels[String(mode)];
    return item ? ti(item[0], item[1]) : "--";
  }

  function stopModeTimer() {
    if (modeTimer) { clearTimeout(modeTimer); modeTimer = null; }
  }

  function parseFuncs(s) {
    var arr = String(s || "").split(",");
    var out = [];
    for (var i = 0; i < arr.length; i++) {
      var t = $.trim(arr[i]);
      if (t) { out.push(t); }
    }
    return out;
  }

  function funcsEqual(a, b) {
    var A = parseFuncs(a).sort();
    var B = parseFuncs(b).sort();
    if (A.length !== B.length) { return false; }
    for (var i = 0; i < A.length; i++) { if (A[i] !== B[i]) { return false; } }
    return true;
  }

  function funcsHasNet(f) {
    return $.inArray("rndis", f) !== -1 || $.inArray("ecm", f) !== -1 || $.inArray("mbim", f) !== -1;
  }

  function isWindowsHost() {
    try {
      var p = (navigator.userAgentData && navigator.userAgentData.platform) || navigator.platform || "";
      return /win/i.test(p);
    } catch (e) { return false; }
  }

  function setFuncBoxes(c) {
    $("#nicFuncAdb").prop("checked", !!c.adb);
    $("#nicFuncRndis").prop("checked", !!c.rndis);
    $("#nicFuncDiag").prop("checked", !!c.diag);
    $("#nicFuncSerial").prop("checked", !!c.serial);
    $("#nicFuncAcm").prop("checked", !!c.acm);
  }

  function readFuncBoxes() {
    return {
      adb: $("#nicFuncAdb").prop("checked"),
      rndis: $("#nicFuncRndis").prop("checked"),
      diag: $("#nicFuncDiag").prop("checked"),
      serial: $("#nicFuncSerial").prop("checked"),
      acm: $("#nicFuncAcm").prop("checked")
    };
  }

  function buildFuncs(c, net) {
    var s = "";
    if (c.rndis) { s += normalizeNet(net) + ","; }
    if (c.diag) { s += "diag,"; }
    if (c.adb) { s += "adb,"; }
    if (c.serial) { s += "serial,"; }
    if (c.acm) { s += "acm,"; }
    if (s.charAt(s.length - 1) === ",") { s = s.substring(0, s.length - 1); }
    return s;
  }

  function applyModeDefaults() {
    var m = String($("#nicMode").val() || "1");
    var arr = MODE_DEFAULT_FUNCS[m] || [];
    setFuncBoxes({
      adb: $.inArray("adb", arr) !== -1,
      rndis: $.inArray("rndis", arr) !== -1,
      diag: $.inArray("diag", arr) !== -1,
      serial: $.inArray("serial", arr) !== -1,
      acm: $.inArray("acm", arr) !== -1
    });
  }

  function renderState(r) {
    var mode = (r && typeof r.mode !== "undefined") ? String(r.mode) : (r && r.adb ? "1" : "0");
    currentMode = mode;
    currentFuncs = (r && r.functions) ? String(r.functions) : "";
    currentNet = normalizeNet(r && r.net_type);
    currentNetNv = (r && r.net_nv) ? String(r.net_nv) : NET_NV[currentNet];
    var txt = modeText(mode);
    if (r && r.custom) { txt += ti("nic_mode_custom", "（自定义）"); }
    $("#nicModeState").text(txt);
    $("#nicMode").val(mode);
    $("#nicNetType").val(currentNet);
    updateNetLabels();
    var f = parseFuncs(currentFuncs);
    function has(n) { return $.inArray(n, f) !== -1; }
    setFuncBoxes({
      adb: has("adb"),
      rndis: has("rndis") || has("ecm") || has("mbim"),
      diag: has("diag"),
      serial: has("serial"),
      acm: has("acm")
    });
  }

  function refreshStatus(quiet) {
    return api("/nic/adb", null, 3000).done(function (r) {
      if (r && r.result === "success") {
        renderState(r);
      } else if (!quiet) {
        errorOverlay("nic_read_failed");
      }
    }).fail(function () {
      if (!quiet) { errorOverlay("nic_read_failed"); }
    });
  }

  function nextApplyPoll(token, wantMode, wantFuncs, wantNetNv, timeoutKey, pollMax, tries) {
    if (tries >= (pollMax || MODE_POLL_MAX)) {
      $("#btnNicSave").prop("disabled", false);
      errorOverlay(timeoutKey || "nic_mode_timeout");
      refreshStatus(true);
      return;
    }
    modeTimer = setTimeout(function () {
      modeTimer = null;
      if (token !== modeToken) { return; }
      api("/nic/adb", null, 1500).done(function (r) {
        if (token !== modeToken) { return; }
        if (r && r.result === "success") {
          renderState(r);
          if (String(r.mode) === wantMode && funcsEqual(r.functions, wantFuncs) &&
              String(r.net_nv || "") === wantNetNv) {
            $("#btnNicSave").prop("disabled", false);
            successOverlay("nic_mode_ok");
            return;
          }
        }
        nextApplyPoll(token, wantMode, wantFuncs, wantNetNv, timeoutKey, pollMax, tries + 1);
      }).fail(function () {
        if (token !== modeToken) { return; }
        nextApplyPoll(token, wantMode, wantFuncs, wantNetNv, timeoutKey, pollMax, tries + 1);
      });
    }, 800);
  }

  function applyAll() {
    var wantMode = String($("#nicMode").val() || "1");
    if (!/^[0-3]$/.test(wantMode)) { wantMode = "1"; }
    var wantNet = normalizeNet($("#nicNetType").val());
    var wantNetNv = NET_NV[wantNet];
    var c = readFuncBoxes();
    var wantFuncs = buildFuncs(c, wantNet);
    if (!wantFuncs) {
      showAlert("nic_func_invalid");
      return;
    }
    if (wantMode === currentMode && funcsEqual(currentFuncs, wantFuncs) && wantNetNv === currentNetNv) {
      showAlert("setting_no_change");
      return;
    }
    /* prompts only reflect what this exact change does: losing net/adb, or switching to a NIC
     * type that cannot work on the current host/firmware */
    var curF = parseFuncs(currentFuncs);
    var curNetOn = funcsHasNet(curF);
    var curAdbOn = $.inArray("adb", curF) !== -1;
    var netSwitch = c.rndis && (!curNetOn || wantNet !== currentNet);
    var netRemoved = curNetOn && !c.rndis;
    var riskyNet = wantNet === "mbim" || (wantNet === "ecm" && isWindowsHost());
    var tips = [];
    if (netRemoved) { tips.push(ti("nic_tip_net_off", "USB 网卡将关闭")); }
    if (curAdbOn && !c.adb) { tips.push(ti("nic_tip_adb_off", "ADB 调试将关闭")); }
    if (netSwitch) {
      if (wantNet === "mbim") {
        tips.push(ti("nic_tip_mbim", "当前固件 MBIM 可能不可用（Windows 下设备报代码 43）"));
      } else if (wantNet === "ecm" && isWindowsHost()) {
        tips.push(ti("nic_tip_ecm_win", "ECM 在 Windows 下无驱动，USB 网卡将不可用"));
      }
    }
    var timeoutKey = "nic_mode_timeout";
    var pollMax = MODE_POLL_MAX;
    if (netSwitch || netRemoved) {
      timeoutKey = "nic_net_timeout_lost";
      pollMax = (netRemoved || (netSwitch && riskyNet)) ? 8 : 15;
    }
    function submit() {
      var token = ++modeToken;
      var pollStarted = false;
      stopModeTimer();
      function startPoll() {
        if (pollStarted) { return; }
        pollStarted = true;
        nextApplyPoll(token, wantMode, wantFuncs, wantNetNv, timeoutKey, pollMax, 0);
      }
      showLoading("nic_mode_applying");
      $("#btnNicSave").prop("disabled", true);
      api("/nic/apply", {
        mode: wantMode,
        net: wantNet,
        adb: c.adb ? "1" : "0",
        rndis: c.rndis ? "1" : "0",
        diag: c.diag ? "1" : "0",
        serial: c.serial ? "1" : "0",
        acm: c.acm ? "1" : "0"
      }, 8000).done(function (r) {
        if (token !== modeToken) { return; }
        if (r && r.result === "success") {
          if (r.changed === false) {
            $("#btnNicSave").prop("disabled", false);
            successOverlay("nic_mode_ok");
            refreshStatus(true);
            return;
          }
          startPoll();
        } else {
          $("#btnNicSave").prop("disabled", false);
          errorOverlay(errorKey(r));
          refreshStatus(true);
        }
      }).fail(function () {
        if (token !== modeToken) { return; }
        /* USB 重新枚举时连接会被 reset，继续轮询状态确认结果 */
        startPoll();
      });
    }
    function revert() { refreshStatus(true); }
    if (tips.length) {
      showConfirm(tips.join(ti("nic_tip_sep", "；")), { ok: submit, no: revert });
      return;
    }
    submit();
  }

  return {
    init: function () {
      if (window.Z39EXT && window.Z39EXT.ensureI18n) { window.Z39EXT.ensureI18n(); }
      var container = document.getElementById("container");
      if (container) {
        ko.cleanNode(container);
        ko.applyBindings(new NicConfigViewModel(), container);
      }
      modeToken++;
      stopModeTimer();
      $("#btnNicSave").prop("disabled", false).off("click.nic").on("click.nic", applyAll);
      $("#nicMode").off("change.nic").on("change.nic", applyModeDefaults);
      $("#nicNetType").off("change.nic").on("change.nic", updateNetLabels);
      refreshStatus(true);
    }
  };
});
