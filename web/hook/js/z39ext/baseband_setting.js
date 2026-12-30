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

  function BasebandViewModel() {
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

  function rawMac(v) {
    return String(v || "").toUpperCase().replace(/[^0-9A-F]/g, "").slice(0, 12);
  }

  function formatMac(v) {
    return rawMac(v).replace(/(.{2})(?=.)/g, "$1:");
  }

  function showMsg(text, ok) {
    var el = $("#basebandMsg");
    el.text(text || "");
    el.css("color", ok ? "#3f6b32" : "#9b3d2e");
  }

  function errorText(r) {
    var code = r && r.error ? String(r.error) : "";
    if (code === "not_login") { return ti("baseband_not_login", "登录状态失效，请重新登录"); }
    if (code === "invalid_ttl") { return ti("baseband_ttl_invalid", "TTL 必须为 1-255 的数字"); }
    if (code === "invalid_sn") { return ti("baseband_sn_invalid", "SN必须为14-32位字母或数字"); }
    if (code === "invalid_imei") { return ti("baseband_imei_invalid", "IMEI必须为15位数字"); }
    if (code === "invalid_wifi_mac" || code === "invalid_lan_mac" || code === "invalid_mac") {
      return ti("baseband_mac_invalid", "MAC地址必须为12位十六进制");
    }
    return ti("baseband_fail", "操作失败");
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

  function refresh(showOk) {
    if (showOk !== false) { showMsg(ti("baseband_loading", "正在读取..."), true); }
    api("/baseband/status").done(function (r) {
      if (r && r.result === "success") {
        var wifiMac = rawMac(r.wifi_mac || "");
        var lanMac = rawMac(r.lan_mac || "");
        $("#basebandSn").val(r.sn || "");
        $("#basebandImei").val(r.imei || "");
        $("#basebandWifiMac").val(formatMac(wifiMac));
        $("#basebandLanMac").val(formatMac(lanMac));
        window.__basebandOrig = {
          sn: r.sn || "",
          imei: r.imei || "",
          wifi_mac: wifiMac,
          lan_mac: lanMac
        };
        if (showOk !== false) { showMsg(ti("baseband_read_ok", "读取成功"), true); }
      } else {
        showMsg(errorText(r), false);
      }
    }).fail(function () {
      showMsg(ti("baseband_fail", "操作失败"), false);
    });
  }

  function save() {
    var sn = $.trim($("#basebandSn").val());
    var imei = $.trim($("#basebandImei").val());
    var wifiMac = rawMac($("#basebandWifiMac").val());
    var lanMac = rawMac($("#basebandLanMac").val());
    var orig = window.__basebandOrig || { sn: "", imei: "", wifi_mac: "", lan_mac: "" };
    var steps = [];
    if (sn !== orig.sn) {
      if (!/^[0-9A-Za-z]{14,32}$/.test(sn)) { showMsg(ti("baseband_sn_invalid", "SN必须为14-32位字母或数字"), false); return; }
      steps.push({ kind: "sn", path: "/baseband/set_sn", payload: { sn: sn }, value: sn });
    }
    if (imei !== orig.imei) {
      if (!/^[0-9]{15}$/.test(imei)) { showMsg(ti("baseband_imei_invalid", "IMEI必须为15位数字"), false); return; }
      steps.push({ kind: "imei", path: "/baseband/set_imei", payload: { imei: imei }, value: imei });
    }
    if (wifiMac !== orig.wifi_mac) {
      if (!/^[0-9A-F]{12}$/.test(wifiMac)) { showMsg(ti("baseband_mac_invalid", "MAC地址必须为12位十六进制"), false); return; }
      steps.push({ kind: "wifi_mac", path: "/baseband/set_wifi_mac", payload: { wifi_mac: wifiMac }, value: wifiMac });
    }
    if (lanMac !== orig.lan_mac) {
      if (!/^[0-9A-F]{12}$/.test(lanMac)) { showMsg(ti("baseband_mac_invalid", "MAC地址必须为12位十六进制"), false); return; }
      steps.push({ kind: "lan_mac", path: "/baseband/set_lan_mac", payload: { lan_mac: lanMac }, value: lanMac });
    }
    if (!steps.length) {
      showMsg(ti("baseband_unchanged", "内容未修改"), true);
      return;
    }
    showMsg(ti("baseband_saving", "正在保存..."), true);
    (function next(i) {
      if (i >= steps.length) {
        showMsg(ti("baseband_saved", "保存成功，请重启设备生效"), true);
        refresh(false);
        return;
      }
      var step = steps[i];
      api(step.path, step.payload).done(function (r) {
        if (r && r.result === "success") {
          orig[step.kind] = step.value;
          window.__basebandOrig = orig;
          next(i + 1);
        } else {
          showMsg(errorText(r), false);
        }
      }).fail(function () {
        showMsg(ti("baseband_fail", "操作失败"), false);
      });
    })(0);
  }

  function reboot() {
    showMsg(ti("baseband_rebooting", "正在重启设备..."), true);
    $.post("/reqproc/proc_post", { goformId: "REBOOT_DEVICE" }, function (r) {
      if (!r || r.result !== "success") {
        showMsg(ti("baseband_fail", "操作失败"), false);
      }
    }, "json").fail(function () {
      showMsg(ti("baseband_fail", "操作失败"), false);
    });
  }

  function loadTtl() {
    api("/ttl/status").done(function (r) {
      if (r && r.result === "success" && r.ttl >= 1) {
        var sel = document.getElementById("basebandTtl");
        if (sel) {
          var v = String(r.ttl);
          var found = false;
          for (var i = 0; i < sel.options.length; i++) { if (sel.options[i].value === v) { found = true; break; } }
          if (!found) {
            var op = document.createElement("option");
            op.value = v; op.textContent = v;
            sel.appendChild(op);
          }
          sel.value = v;
        }
        $("#basebandTtlRow").show();
      } else {
        $("#basebandTtlRow").hide();
      }
    });
  }

  function applyTtl() {
    var v = parseInt($("#basebandTtl").val(), 10);
    var msg = $("#ttlMsg");
    if (!(v >= 1 && v <= 255)) { msg.text(ti("baseband_ttl_invalid", "TTL 必须为 1-255 的数字")).css("color", "#9b3d2e"); return; }
    $("#btnTtlApply").prop("disabled", true);
    api("/ttl/set", { ttl: v }).done(function (r) {
      if (r && r.result === "success") {
        msg.text(ti("baseband_ttl_applied", "TTL 已设置为 ") + r.ttl).css("color", "#3f6b32");
      } else {
        msg.text(errorText(r)).css("color", "#9b3d2e");
      }
    }).fail(function () {
      msg.text(ti("baseband_fail", "操作失败")).css("color", "#9b3d2e");
    }).always(function () {
      $("#btnTtlApply").prop("disabled", false);
    });
  }

  function bindMacFormat(sel) {
    $(sel).off("input.baseband blur.baseband").on("input.baseband blur.baseband", function () {
      $(this).val(formatMac($(this).val()));
    });
  }

  return {
    init: function () {
      if (window.Z39EXT && window.Z39EXT.ensureI18n) { window.Z39EXT.ensureI18n(); }
      var container = document.getElementById("container");
      if (container) {
        ko.cleanNode(container);
        ko.applyBindings(new BasebandViewModel(), container);
      }
      bindMacFormat("#basebandWifiMac");
      bindMacFormat("#basebandLanMac");
      $("#btnBasebandRead").off("click.baseband").on("click.baseband", function () { refresh(true); });
      $("#btnBasebandSave").off("click.baseband").on("click.baseband", save);
      $("#btnBasebandReboot").off("click.baseband").on("click.baseband", reboot);
      $("#btnTtlApply").off("click.baseband").on("click.baseband", applyTtl);
      refresh(true);
      loadTtl();
    }
  };
});
