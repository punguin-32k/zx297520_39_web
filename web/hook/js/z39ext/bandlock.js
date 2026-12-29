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

  function BandLockViewModel() {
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

  function splitBands(s) {
    return String(s || "").split(",").map(function (x) { return $.trim(x); }).filter(function (x) { return x; });
  }

  function formatReside(v) {
    var s = $.trim(String(v || ""));
    if (!s) { return "--"; }
    var parts = s.split(",");
    if (parts.length >= 2) {
      if (parts[0] === "3") {
        if (parts[1] === "255") { return ti("band_no_reside", "无有效驻留频段"); }
        return "B" + parts[1];
      }
      return ti("band_non_lte", "非LTE模式") + " (" + parts[0] + ")";
    }
    if (s === "0") { return "--"; }
    return s;
  }

  function errorKey(r) {
    var code = r && r.error ? String(r.error) : "";
    if (code === "not_login") { return "baseband_not_login"; }
    if (code === "invalid_band_list") { return "band_invalid"; }
    if (code === "read_failed") { return "band_read_failed"; }
    return "band_lock_fail";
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

  function renderList(r) {
    var support = splitBands(r.support);
    var locked = splitBands(r.locked);
    $("#bandReside").text(formatReside(r.reside));
    $("#bandLocked").text(locked.length ? locked.join(", ") : ti("band_lock_none", "未锁定"));
    var html = [];
    for (var i = 0; i < support.length; i++) {
      var b = support[i];
      var checked = $.inArray(b, locked) !== -1 ? ' checked="checked"' : "";
      html.push('<label style="display:inline-block;margin-right:15px;font-weight:normal;cursor:pointer;"><input type="checkbox" class="band-checkbox" value="' + b + '"' + checked + '/> ' + b + '</label>');
    }
    $("#bandSelection").html(html.join(""));
  }

  function refresh() {
    api("/band/status").done(function (r) {
      if (r && r.result === "success") {
        renderList(r);
      } else {
        errorOverlay(errorKey(r));
      }
    }).fail(function () {
      errorOverlay("band_read_failed");
    });
  }

  function lockSelected() {
    var selected = [];
    $("#bandSelection .band-checkbox:checked").each(function () { selected.push($(this).val()); });
    if (!selected.length) {
      showAlert("band_select_empty");
      return;
    }
    showLoading("band_locking");
    api("/band/set_lock", { band_list: selected.join(",") }).done(function (r) {
      if (r && r.result === "success") {
        successOverlay("band_lock_success");
        refresh();
      } else {
        errorOverlay(errorKey(r));
      }
    }).fail(function () {
      errorOverlay("band_lock_fail");
    });
  }

  return {
    init: function () {
      if (window.Z39EXT && window.Z39EXT.ensureI18n) { window.Z39EXT.ensureI18n(); }
      var container = document.getElementById("container");
      if (container) {
        ko.cleanNode(container);
        ko.applyBindings(new BandLockViewModel(), container);
      }
      $("#btnBandLockSave").off("click.bandlock").on("click.bandlock", lockSelected);
      refresh();
    }
  };
});
