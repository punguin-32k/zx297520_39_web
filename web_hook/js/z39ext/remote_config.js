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

  function render(r) {
    $("#remoteEnabled").val(r.enabled ? "1" : "0");
    $("#remoteName").val(r.server_name || "");
    $("#remoteUri").val(r.uri_field || "");
    $("#remotePort").val(r.server_port || "");
    if (r.running) {
      $("#remoteState").text(ti("remote_running", "运行中") + "（" + ti("remote_pid", "PID") + " " + (r.pid || 0) + "）").css("color", "#3f6b32");
      $("#remotePs").text(r.ps || "");
    } else {
      $("#remoteState").text(ti("remote_stopped", "未运行")).css("color", "#9b3d2e");
      $("#remotePs").text("-");
    }
  }

  function refresh(showOk) {
    if (showOk !== false) { showMsg(ti("remote_loading", "正在读取..."), true); }
    api("/remote/status").done(function (r) {
      if (r && r.result === "success") {
        render(r);
        if (showOk !== false) { showMsg(ti("remote_read_ok", "读取成功"), true); }
      } else {
        showMsg(errorText(r), false);
      }
    }).fail(function () {
      showMsg(ti("remote_fail", "操作失败"), false);
    });
  }

  function save() {
    var enabled = $("#remoteEnabled").val() === "1" ? "1" : "0";
    var name = $.trim($("#remoteName").val());
    var uri = $.trim($("#remoteUri").val());
    var port = $.trim($("#remotePort").val());
    if (!name) { showMsg(ti("remote_invalid_name", "请输入服务器域名"), false); return; }
    if (!uri) { showMsg(ti("remote_invalid_uri", "请输入服务器地址"), false); return; }
    if (!/^[0-9]{1,5}$/.test(port) || parseInt(port, 10) < 1 || parseInt(port, 10) > 65535) {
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
