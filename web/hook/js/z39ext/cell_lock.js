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

  function CellLockViewModel() {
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

  function errorText(r) {
    var code = r && r.error ? String(r.error) : "";
    if (code === "not_login") { return "baseband_not_login"; }
    if (code === "read_failed") { return "cell_read_failed"; }
    return "cell_lock_fail";
  }

  function api(path, data) {
    return $.ajax({
      url: apiBase() + path,
      type: data ? "POST" : "GET",
      data: data || {},
      dataType: "json",
      cache: false,
      timeout: 30000
    });
  }

  var lastCell = null;

  function renderCell(r) {
    lastCell = r;
    window.__cellInfo = { ci: r.ci || "", arfcn: r.arfcn || "", pci: r.pci || "" };
    $("#cellArfcn").text(r.arfcn || "--");
    $("#cellPci").text(r.pci || "--");
    $("#cellBand").text(r.band ? "B" + r.band : "--");
    var state = String(r.cell_lock_state || "");
    if (state === "1") { $("#cellLockState").text(ti("cell_locked", "已锁定")); }
    else if (state === "0") { $("#cellLockState").text(ti("cell_unlocked", "未锁定")); }
    else { $("#cellLockState").text("--"); }
    var set = String(r.cell_lock_set || "").split(",");
    var la = set[0] || "";
    var lp = set.length > 1 ? set[1] : "";
    if (lp === "65535") { lp = ""; }
    $("#cellLockedArfcn").text(la || "--");
    $("#cellLockedPci").text(lp || "--");
  }

  function refreshCell(loud) {
    var beep = loud !== false;
    api("/cell/status").done(function (r) {
      if (r && r.result === "success") {
        renderCell(r);
      } else if (beep) {
        errorOverlay(errorText(r));
      }
    }).fail(function () {
      if (beep) { errorOverlay("cell_read_failed"); }
    });
  }

  var neighborTimer = null;
  var neighborToken = 0;
  var neighborTries = 0;
  var NEIGHBOR_MAX_TRIES = 75;
  var NEIGHBOR_POLL_MS = 2000;
  var neighborAutoRetry = 0;
  var scanTicker = null;
  var scanElapsed = 0;
  var scanElapsedAt = 0;
  var scanAvg = 0;

  function stopNeighborTimer() {
    if (neighborTimer) { clearTimeout(neighborTimer); neighborTimer = null; }
  }

  function stopScanTicker() {
    if (scanTicker) { clearInterval(scanTicker); scanTicker = null; }
  }

  function tiFmt(key, fallback, n) {
    try {
      if ($.i18n && $.i18n.prop) {
        var text = $.i18n.prop(key, n);
        if (text && text !== key && text.indexOf("{") < 0) { return text; }
      }
    } catch (e) {}
    return String(fallback).replace("{0}", String(n));
  }

  function scanStatusText() {
    var used = scanElapsed + Math.floor((new Date().getTime() - scanElapsedAt) / 1000);
    if (used < 0) { used = 0; }
    var base = ti("neighbor_scanning", "正在搜索附近小区...");
    if (scanAvg > 0) {
      var eta = scanAvg - used;
      if (eta > 0) {
        return base + " " + tiFmt("neighbor_scanning_eta", "（预计还需约 {0} 秒）", eta);
      }
    }
    return base + " " + tiFmt("neighbor_scanning_elapsed", "（已用 {0} 秒）", used);
  }

  function updateScanStatus() {
    renderNeighborStatus(scanStatusText());
  }

  function renderNeighborStatus(text) {
    $("#neighborBody").html('<tr><td colspan="6">' + text + '</td></tr>');
  }

  function renderNeighbors(r) {
    var cells = (r && r.cells) || [];
    var tbody = $("#neighborBody");
    if (!cells.length) {
      renderNeighborStatus(ti("neighbor_none", "暂无附近小区信息"));
      return;
    }
    var cur = window.__cellInfo || {};
    var html = [];
    for (var i = 0; i < cells.length; i++) {
      var c = cells[i];
      var serving = false;
      if (cur.ci && c.ci && String(c.ci) === String(cur.ci)) { serving = true; }
      else if (c.arfcn && c.pci && String(c.arfcn) === String(cur.arfcn) && String(c.pci) === String(cur.pci)) { serving = true; }
      var bandTxt = (c.band ? "B" + c.band : "--") + (serving ? " (" + ti("neighbor_serving", "当前") + ")" : "");
      var rsrp = c.rsrp ? (String(c.rsrp) + " dBm") : "--";
      var action = "--";
      if (c.arfcn) {
        action = '<input type="button" class="btn btn-primary neighbor-pick" data-arfcn="' + c.arfcn + '" data-pci="' + (c.pci || "") + '" value="' + ti("neighbor_select", "选择") + '"/>';
      }
      html.push("<tr><td>" + bandTxt + "</td><td>" + (c.arfcn || "--") + "</td><td>" + (c.pci || "--") + "</td><td>" + (c.ci || "--") + "</td><td>" + rsrp + "</td><td>" + action + "</td></tr>");
    }
    tbody.html(html.join(""));
  }

  function refreshNeighbors(force) {
    var token = ++neighborToken;
    stopNeighborTimer();
    if (force) {
      neighborTries = 0;
      scanElapsed = 0;
      scanElapsedAt = new Date().getTime();
      scanAvg = 0;
      renderNeighborStatus(ti("neighbor_scanning", "正在搜索附近小区..."));
    }
    api("/cell/neighbors" + (force ? "?force=1" : "")).done(function (r) {
      if (token !== neighborToken) { return; }
      if (r && r.result === "success") {
        var cells = r.cells || [];
        if (cells.length) {
          neighborTries = 0;
          stopScanTicker();
          renderNeighbors(r);
          return;
        }
        if (r.scanning === false) {
          var wasScanning = neighborTries > 0;
          neighborTries = 0;
          stopScanTicker();
          if (wasScanning) {
            if (neighborAutoRetry < 1) {
              neighborAutoRetry++;
              refreshNeighbors(true);
              return;
            }
            renderNeighbors({ cells: [] });
          } else {
            renderNeighborStatus(ti("neighbor_idle", "点击“刷新”搜索附近小区"));
          }
          return;
        }
        if (typeof r.elapsed !== "undefined") {
          scanElapsed = parseInt(r.elapsed, 10) || 0;
          scanElapsedAt = new Date().getTime();
        }
        if (typeof r.avg !== "undefined") {
          scanAvg = parseInt(r.avg, 10) || 0;
        }
        if (neighborTries < NEIGHBOR_MAX_TRIES) {
          neighborTries++;
          if (!scanTicker) {
            scanTicker = setInterval(function () {
              if (neighborTries > 0) { updateScanStatus(); }
            }, 1000);
          }
          updateScanStatus();
          neighborTimer = setTimeout(function () {
            neighborTimer = null;
            refreshNeighbors(false);
          }, NEIGHBOR_POLL_MS);
          return;
        }
        neighborTries = 0;
        stopScanTicker();
        renderNeighbors({ cells: [] });
      } else {
        stopScanTicker();
        renderNeighborStatus(ti("neighbor_read_failed", "获取附近小区信息失败"));
      }
    }).fail(function () {
      if (token !== neighborToken) { return; }
      stopScanTicker();
      renderNeighborStatus(ti("neighbor_read_failed", "获取附近小区信息失败"));
    });
  }

  function setCellLock() {
    var enable = $("#cellLockEnable").val();
    var arfcn = $.trim($("#cellLockArfcn").val());
    var pci = $.trim($("#cellLockPci").val());
    if (enable === "1") {
      if (!/^\d{1,6}$/.test(arfcn)) {
        showAlert("cell_lock_arfcn_required");
        return;
      }
      if (pci && !/^\d{1,3}$/.test(pci)) {
        showAlert("cell_lock_pci_invalid");
        return;
      }
    }
    showLoading("cell_applying");
    api("/cell/set_lock", { lc: enable, arfcn: arfcn, pci: pci }).done(function (r) {
      if (r && r.result === "success") {
        successOverlay("cell_lock_success");
        refreshCell(false);
      } else {
        errorOverlay(errorText(r));
      }
    }).fail(function () {
      errorOverlay("cell_lock_fail");
    });
  }

  function restoreCellForm() {
    var r = lastCell;
    if (!r) {
      showAlert("cell_read_failed");
      return;
    }
    var state = String(r.cell_lock_state || "");
    var set = String(r.cell_lock_set || "").split(",");
    var la = set[0] || "";
    var lp = set.length > 1 ? set[1] : "";
    if (lp === "65535") { lp = ""; }
    if (state === "1") {
      $("#cellLockEnable").val("1");
      $("#cellLockArfcn").val(la);
      $("#cellLockPci").val(lp);
    } else {
      $("#cellLockEnable").val("0");
      $("#cellLockArfcn").val("");
      $("#cellLockPci").val("");
    }
    showAlert("cell_restored");
  }

  return {
    init: function () {
      if (window.Z39EXT && window.Z39EXT.ensureI18n) { window.Z39EXT.ensureI18n(); }
      var container = document.getElementById("container");
      if (container) {
        ko.cleanNode(container);
        ko.applyBindings(new CellLockViewModel(), container);
      }
      lastCell = null;
      $("#btnCellLockSave").off("click.celllock").on("click.celllock", setCellLock);
      $("#btnCellRefresh").off("click.celllock").on("click.celllock", function () {
        neighborAutoRetry = 0;
        refreshCell(true);
        refreshNeighbors(true);
      });
      $("#btnCellRestore").off("click.celllock").on("click.celllock", restoreCellForm);
      $("#neighborBody").off("click.celllock").on("click.celllock", ".neighbor-pick", function () {
        var arfcn = $(this).attr("data-arfcn") || "";
        var pci = $(this).attr("data-pci") || "";
        $("#cellLockArfcn").val(arfcn);
        $("#cellLockPci").val(pci);
        $("#cellLockEnable").val("1");
        var box = document.getElementById("cellLockArfcn");
        if (box && box.scrollIntoView) {
          try { box.scrollIntoView({ behavior: "smooth", block: "center" }); }
          catch (e) { box.scrollIntoView(); }
        }
      });
      stopNeighborTimer();
      stopScanTicker();
      neighborToken++;
      neighborTries = 0;
      neighborAutoRetry = 0;
      scanElapsed = 0;
      scanAvg = 0;
      scanElapsedAt = new Date().getTime();
      refreshCell(true);
      refreshNeighbors(false);
    }
  };
});
