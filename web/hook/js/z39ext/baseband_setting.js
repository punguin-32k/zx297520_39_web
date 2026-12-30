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

  function errorKey(r) {
    var code = r && r.error ? String(r.error) : "";
    if (code === "not_login") { return "baseband_not_login"; }
    if (code === "invalid_ttl") { return "baseband_ttl_invalid"; }
    if (code === "invalid_sn") { return "baseband_sn_invalid"; }
    if (code === "invalid_imei") { return "baseband_imei_invalid"; }
    if (code === "invalid_wifi_mac" || code === "invalid_lan_mac" || code === "invalid_mac") {
      return "baseband_mac_invalid";
    }
    if (code === "invalid_port") { return "adbd_port_invalid"; }
    if (code === "invalid_adbd" || code === "invalid_tcp") { return "adbd_invalid"; }
    return "baseband_fail";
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

  function applyStatus(r) {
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
  }

  function refresh(interactive) {
    if (interactive) { showLoading("baseband_loading"); }
    api("/baseband/status").done(function (r) {
      if (r && r.result === "success") {
        applyStatus(r);
        if (interactive) { successOverlay("baseband_read_ok"); }
      } else {
        errorOverlay(errorKey(r));
      }
    }).fail(function () {
      errorOverlay("baseband_fail");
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
      if (!/^[0-9A-Za-z]{14,32}$/.test(sn)) { showAlert("baseband_sn_invalid"); return; }
      steps.push({ kind: "sn", path: "/baseband/set_sn", payload: { sn: sn }, value: sn });
    }
    if (imei !== orig.imei) {
      if (!/^[0-9]{15}$/.test(imei)) { showAlert("baseband_imei_invalid"); return; }
      steps.push({ kind: "imei", path: "/baseband/set_imei", payload: { imei: imei }, value: imei });
    }
    if (wifiMac !== orig.wifi_mac) {
      if (!/^[0-9A-F]{12}$/.test(wifiMac)) { showAlert("baseband_mac_invalid"); return; }
      steps.push({ kind: "wifi_mac", path: "/baseband/set_wifi_mac", payload: { wifi_mac: wifiMac }, value: wifiMac });
    }
    if (lanMac !== orig.lan_mac) {
      if (!/^[0-9A-F]{12}$/.test(lanMac)) { showAlert("baseband_mac_invalid"); return; }
      steps.push({ kind: "lan_mac", path: "/baseband/set_lan_mac", payload: { lan_mac: lanMac }, value: lanMac });
    }
    if (!steps.length) {
      showAlert("baseband_unchanged");
      return;
    }
    showLoading("baseband_saving");
    (function next(i) {
      if (i >= steps.length) {
        successOverlay("baseband_saved");
        return;
      }
      var step = steps[i];
      api(step.path, step.payload).done(function (r) {
        if (r && r.result === "success") {
          orig[step.kind] = step.value;
          window.__basebandOrig = orig;
          next(i + 1);
        } else {
          errorOverlay(errorKey(r));
        }
      }).fail(function () {
        errorOverlay("baseband_fail");
      });
    })(0);
  }

  function reboot() {
    showLoading("baseband_rebooting");
    $.post("/reqproc/proc_post", { goformId: "REBOOT_DEVICE" }, function (r) {
      if (!r || r.result !== "success") {
        errorOverlay("baseband_fail");
      }
    }, "json").fail(function () {
      errorOverlay("baseband_fail");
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
        msg.text(ti(errorKey(r), "操作失败")).css("color", "#9b3d2e");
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

  function adbdMsg(key) {
    var ok = (key === "adbd_applied" || key === "adbd_unchanged");
    $("#adbdMsg").text(ti(key, key)).css("color", ok ? "#3f6b32" : "#9b3d2e");
  }

  function syncAdbdPort() {
    var on = $("#adbdTcp").val() === "1";
    var inp = $("#adbdPort");
    inp.prop("disabled", !on);
    inp.css("opacity", on ? "1" : "0.55");
  }

  function applyAdbd(r) {
    var st = $("#adbdStatus");
    st.text(r.adbd ? ti("adbd_running", "运行中") : ti("adbd_stopped", "未运行"))
      .css("color", r.adbd ? "#3f6b32" : "#9b3d2e");
    $("#adbdEnable").val(r.adbd ? "1" : "0");
    $("#adbdTcp").val(r.tcp_enabled ? "1" : "0");
    if (r.tcp_enabled && r.tcp_port) { $("#adbdPort").val(r.tcp_port); }
    else if (!$("#adbdPort").val()) { $("#adbdPort").val("5555"); }
    syncAdbdPort();
  }

  function loadAdbd() {
    api("/adbd/status").done(function (r) {
      if (r && r.result === "success") { applyAdbd(r); }
    });
  }

  function saveAdbd() {
    var adbd = $("#adbdEnable").val() === "1" ? 1 : 0;
    var tcp = $("#adbdTcp").val() === "1" ? 1 : 0;
    var portStr = $.trim($("#adbdPort").val());
    var pv = 0;
    if (tcp) {
      pv = /^[0-9]{1,5}$/.test(portStr) ? parseInt(portStr, 10) : 0;
      if (!(pv >= 1 && pv <= 65535)) { adbdMsg("adbd_port_invalid"); return; }
    }
    $("#btnAdbdApply").prop("disabled", true);
    api("/adbd/set", { adbd: adbd, tcp: tcp, port: tcp ? pv : "" }).done(function (r) {
      if (r && r.result === "success") {
        applyAdbd(r);
        adbdMsg(r.changed ? "adbd_applied" : "adbd_unchanged");
        setTimeout(loadAdbd, 600);
      } else {
        adbdMsg(errorKey(r));
      }
    }).fail(function () {
      adbdMsg("adbd_fail");
    }).always(function () {
      $("#btnAdbdApply").prop("disabled", false);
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
      $("#btnBasebandRead").off("click.baseband").on("click.baseband", function () { refresh(true); loadAdbd(); });
      $("#btnBasebandSave").off("click.baseband").on("click.baseband", save);
      $("#btnBasebandReboot").off("click.baseband").on("click.baseband", reboot);
      $("#btnTtlApply").off("click.baseband").on("click.baseband", applyTtl);
      $("#adbdTcp").off("change.baseband").on("change.baseband", syncAdbdPort);
      $("#btnAdbdApply").off("click.baseband").on("click.baseband", saveAdbd);
      refresh(false);
      loadTtl();
      loadAdbd();
    }
  };
});
