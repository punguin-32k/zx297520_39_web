/*
 * ZX297520 console - standalone web console for the zx297520_39_web project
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
(function () {
  "use strict";

  var $ = function (id) { return document.getElementById(id); };
  var loginView = $("loginView");
  var appView = $("appView");
  var meta = { version: "1.0.3", project: "https://github.com/punguin-32k/zx297520_39_web", banner: "zx297520_39_webd By punguin-32k" };
  var VERSION_URL = "https://raw.githubusercontent.com/punguin-32k/zx297520_39_web/Build/version";
  var latestVersionLoaded = false;

  var state = {
    tab: "baseband",
    baseband: { sn: "", imei: "", wifi_mac: "", lan_mac: "" },
    band: { support: "", locked: "", reside: "" },
    cell: { status: null, neighborsTimer: null, neighborsTries: 0, neighborsRunning: false, neighborsCells: [] },
    nic: { cur: null, curMode: "1", curFuncs: "", curNet: "rndis", curNetNv: "select_rndis" },
    debug: { type: "at" },
    remoteAvailable: false,
    remoteMode: "",
    remoteCaps: null,
    fotaAvailable: false,
    remote: { timer: null }
  };

  var MODE_NAMES = { "0": "用户模式", "1": "调试模式", "2": "仅 AT 模式", "3": "AMT 模式" };
  var MODE_DEFAULT_FUNCS = { "0": ["rndis"], "1": ["rndis", "diag", "adb", "serial"], "2": ["serial", "diag"], "3": ["serial", "diag"] };
  var NET_NAMES = { rndis: "RNDIS", ecm: "ECM", mbim: "MBIM" };
  var NET_NV = { rndis: "select_rndis", ecm: "select_rndis", mbim: "select_mbim" };

  /* ---------- tiny helpers ---------- */
  function toast(msg, type) {
    var el = $("toast");
    el.textContent = msg;
    el.className = "toast" + (type ? " " + type : "");
    el.classList.remove("hidden");
    clearTimeout(toast._t);
    toast._t = setTimeout(function () { el.classList.add("hidden"); }, 2600);
  }

  function setBusy(show, text) {
    $("busyMask").classList.toggle("hidden", !show);
    if (text) { $("busyText").textContent = text; }
  }

  var modalResolve = null;
  var modalAlert = false;
  var sessionTimer = null;
  var sessionAlertOpen = false;
  var sessionManualLogout = false;

  function alertDialog(title, message) {
    return new Promise(function (resolve) {
      modalResolve = resolve;
      modalAlert = true;
      $("modalTitle").textContent = title || "提示";
      $("modalBody").textContent = message || "";
      $("modalCancel").style.display = "none";
      $("modalMask").classList.remove("hidden");
      try { $("modalOk").focus(); } catch (e) {}
    });
  }
  function confirmDialog(title, message) {
    return new Promise(function (resolve) {
      modalResolve = resolve;
      modalAlert = false;
      $("modalTitle").textContent = title || "确认";
      $("modalBody").textContent = message || "";
      $("modalCancel").style.display = "";
      $("modalMask").classList.remove("hidden");
    });
  }
  function closeModal(ok) {
    if (modalAlert && !ok) { return; }
    $("modalMask").classList.add("hidden");
    var r = modalResolve;
    modalResolve = null;
    modalAlert = false;
    if (r) { r(!!ok); }
  }
  $("modalOk").addEventListener("click", function () { closeModal(true); });
  $("modalCancel").addEventListener("click", function () { closeModal(false); });
  $("modalMask").addEventListener("click", function (e) { if (e.target === $("modalMask")) { closeModal(false); } });

  function encodeForm(data) {
    var parts = [];
    for (var k in data) {
      if (Object.prototype.hasOwnProperty.call(data, k)) {
        parts.push(encodeURIComponent(k) + "=" + encodeURIComponent(data[k] == null ? "" : String(data[k])));
      }
    }
    return parts.join("&");
  }

  function stopSessionWatch() {
    if (sessionTimer) { clearInterval(sessionTimer); sessionTimer = null; }
  }
  function pollSession() {
    fetch("/auth/status", { cache: "no-store" }).then(function (res) { return res.json(); }).then(function (r) {
      if (!r || r.result !== "success") { return; }
      if (r.login === false && !sessionManualLogout && !sessionAlertOpen && !appView.classList.contains("hidden")) {
        handleSessionLost();
      }
    }).catch(function () {});
  }
  function startSessionWatch() {
    stopSessionWatch();
    sessionManualLogout = false;
    sessionAlertOpen = false;
    sessionTimer = setInterval(pollSession, 1000);
  }
  function handleSessionLost() {
    if (sessionAlertOpen) { return; }
    sessionAlertOpen = true;
    stopSessionWatch();
    stopNeighborPolling();
    stopRemotePoll();
    if (modalResolve) {
      var prev = modalResolve;
      modalResolve = null;
      modalAlert = false;
      $("modalMask").classList.add("hidden");
      try { prev(false); } catch (e) {}
    }
    alertDialog("提示", "您的帐户已退出，请重新登录。").then(function () {
      sessionAlertOpen = false;
      showLogin("");
    });
  }
  function handleAuthLost() {
    if (appView.classList.contains("hidden")) { return; }
    if (sessionAlertOpen) { return; }
    handleSessionLost();
  }

  function api(path, data) {
    var opts = { method: data ? "POST" : "GET", cache: "no-store", headers: {} };
    if (data) {
      opts.headers["Content-Type"] = "application/x-www-form-urlencoded";
      opts.body = encodeForm(data);
    }
    return fetch(path, opts).then(function (res) {
      return res.text().then(function (txt) {
        var json;
        try { json = JSON.parse(txt); } catch (e) { throw new Error("响应解析失败: " + txt.slice(0, 80)); }
        if (json && json.error === "not_login") {
          handleAuthLost();
          var err = new Error("not_login");
          err.authLost = true;
          throw err;
        }
        return json;
      });
    });
  }

  function errText(r) {
    var map = {
      not_login: "未登录", invalid_password: "密码错误", missing_password: "请输入密码",
      account_locked: "您的账户已被锁定，请稍后再试",
      invalid_sn: "SN 必须为 14 位字母或数字", invalid_imei: "IMEI 必须为 15 位数字",
      invalid_wifi_mac: "Wi-Fi MAC 格式错误", invalid_lan_mac: "LAN MAC 格式错误",
      invalid_band_list: "频段列表无效", invalid_cell_lock: "频段或 PCI 参数无效",
      invalid_at_cmd: "AT 命令格式错误", invalid_cmd: "命令为空", cmd_too_long: "命令过长",
      invalid_mode: "模式参数无效", invalid_net: "网卡类型无效", invalid_funcs: "功能选择无效",
      write_failed: "写入失败", read_failed: "读取失败", exec_failed: "执行失败", not_found: "接口不存在",
      invalid_user: "用户称呼不能为空或过长（最多 16 字）", invalid_mate: "角色称呼不能为空或过长（最多 16 字）",
      invalid_hint: "登录提示无效（最多两行，每行不超过 160 字节）", invalid_theme: "主题色格式错误（#RRGGBB）",
      invalid_stripes: "背景纹理参数无效", avatar_too_large: "头像不能超过 200KB", bg_too_large: "背景图片过大",
      invalid_image: "仅支持图片文件", upload_failed: "上传失败"
    };
    var code = r && r.error ? String(r.error) : "unknown";
    return map[code] || ("操作失败: " + code);
  }

  /* ---------- theme & login page config ---------- */
  var DEFAULT_AVATAR = "assets/head_cyan.png";
  var DEFAULT_CFG = {
    user: "管理员", mate: "初音",
    hint1: "在原有web登陆后直接访问39web可以无需登录",
    hint2: "此处登陆也会登陆原web",
    theme: "#39C5BB", stripes: true, has_avatar: false, has_bg: false
  };
  var loginCfg = {
    user: DEFAULT_CFG.user, mate: DEFAULT_CFG.mate, hint1: DEFAULT_CFG.hint1, hint2: DEFAULT_CFG.hint2,
    theme: DEFAULT_CFG.theme, stripes: true, has_avatar: false, has_bg: false
  };
  var avatarTs = 0;
  var bgTs = 0;

  function normHex(v) {
    var s = String(v == null ? "" : v).replace(/^\s+|\s+$/g, "");
    if (!/^#?[0-9a-fA-F]{6}$/.test(s)) { return null; }
    if (s.charAt(0) !== "#") { s = "#" + s; }
    return s.toUpperCase();
  }
  function hexRgb(hex) {
    var h = normHex(hex) || "#39C5BB";
    return [parseInt(h.substr(1, 2), 16), parseInt(h.substr(3, 2), 16), parseInt(h.substr(5, 2), 16)];
  }
  function scaleRgb(rgb, f) {
    return [Math.round(rgb[0] * f), Math.round(rgb[1] * f), Math.round(rgb[2] * f)];
  }
  function mixWhite(rgb, f) {
    return [
      Math.round(rgb[0] * f + 255 * (1 - f)),
      Math.round(rgb[1] * f + 255 * (1 - f)),
      Math.round(rgb[2] * f + 255 * (1 - f))
    ];
  }
  function cssHex(rgb) {
    var s = "#";
    for (var i = 0; i < 3; i++) { s += ("0" + rgb[i].toString(16)).slice(-2); }
    return s;
  }
  function themeVars(hex) {
    var h = normHex(hex) || "#39C5BB";
    var rgb = hexRgb(h);
    return {
      "--theme": h,
      "--theme-rgb": rgb[0] + ", " + rgb[1] + ", " + rgb[2],
      "--theme-dark": cssHex(scaleRgb(rgb, 0.82)),
      "--theme-ink": cssHex(scaleRgb(rgb, 0.48)),
      "--theme-link": cssHex(scaleRgb(rgb, 0.62)),
      "--theme-soft": cssHex(mixWhite(rgb, 0.12)),
      "--theme-pale": cssHex(mixWhite(rgb, 0.35)),
      "--theme-light": cssHex(mixWhite(rgb, 0.5)),
      "--side-1": cssHex(scaleRgb(rgb, 0.32)),
      "--side-2": cssHex(scaleRgb(rgb, 0.5)),
      "--side-3": cssHex(scaleRgb(rgb, 0.78))
    };
  }
  function applyVars(el, vars) {
    if (!el) { return; }
    for (var k in vars) {
      if (Object.prototype.hasOwnProperty.call(vars, k)) { el.style.setProperty(k, vars[k]); }
    }
  }
  function applyTheme(hex) {
    var h = normHex(hex) || "#39C5BB";
    applyVars(document.documentElement, themeVars(h));
    loginCfg.theme = h;
  }
  function updateLoginPreviewTheme(hex) {
    var h = normHex(hex) || "#39C5BB";
    applyVars($("lpPreview"), themeVars(h));
  }
  function fillWelcome(el, user, mate) {
    if (!el) { return; }
    el.innerHTML = "";
    el.appendChild(document.createTextNode("欢迎，"));
    var b1 = document.createElement("b"); b1.textContent = user || "管理员"; el.appendChild(b1);
    el.appendChild(document.createTextNode("，"));
    el.appendChild(document.createElement("br"));
    var b2 = document.createElement("b"); b2.textContent = mate || "初音"; el.appendChild(b2);
    el.appendChild(document.createTextNode("在这里等你很久了。"));
  }
  function fillHint(el, h1, h2) {
    if (!el) { return; }
    el.innerHTML = "";
    if (h1) { el.appendChild(document.createTextNode(h1)); }
    if (h2) {
      if (h1) { el.appendChild(document.createElement("br")); }
      el.appendChild(document.createTextNode(h2));
    }
  }
  function setAvatar(has, bust) {
    loginCfg.has_avatar = !!has;
    if (bust) { avatarTs = Date.now(); }
    var src = loginCfg.has_avatar ? ("/loginpage/avatar?t=" + avatarTs) : DEFAULT_AVATAR;
    var la = $("loginAvatar"); if (la) { la.src = src; }
    var ta = $("lpAvatarThumb"); if (ta) { ta.src = src; }
    var pa = $("lpPreviewAvatar"); if (pa) { pa.src = src; }
  }
  function setLoginBg(has, bust) {
    loginCfg.has_bg = !!has;
    if (bust) { bgTs = Date.now(); }
    var url = loginCfg.has_bg ? ("/loginpage/bg?t=" + bgTs) : "";
    var cssUrl = url ? ("url(\"" + url + "\")") : "";
    var ll = $("loginLeft");
    if (ll) {
      ll.classList.toggle("has-bg", !!url);
      if (url) { ll.style.setProperty("--login-bg-url", cssUrl); } else { ll.style.removeProperty("--login-bg-url"); }
    }
    var p = $("lpPreview");
    if (p) {
      p.classList.toggle("has-bg", !!url);
      if (url) { p.style.setProperty("--login-bg-url", cssUrl); } else { p.style.removeProperty("--login-bg-url"); }
    }
    var th = $("lpBgThumb");
    if (th) {
      if (url) {
        th.style.backgroundImage = cssUrl;
        th.classList.add("has-img");
        th.setAttribute("title", "已自定义登录页背景");
      } else {
        th.style.backgroundImage = "";
        th.classList.remove("has-img");
        th.setAttribute("title", "默认渐变背景");
      }
    }
  }
  function loadImageFile(file) {
    return new Promise(function (resolve, reject) {
      var fr = new FileReader();
      fr.onload = function () {
        var img = new Image();
        img.onload = function () { resolve(img); };
        img.onerror = function () { reject(new Error("invalid_image")); };
        img.src = fr.result;
      };
      fr.onerror = function () { reject(new Error("read")); };
      fr.readAsDataURL(file);
    });
  }
  /* Resize + JPEG re-encode in the browser until the blob fits maxBytes. */
  function compressImage(file, maxSide, maxBytes) {
    return loadImageFile(file).then(function (img) {
      var w = img.naturalWidth || img.width;
      var h = img.naturalHeight || img.height;
      if (!w || !h) { throw new Error("invalid_image"); }
      return new Promise(function (resolve, reject) {
        function attempt(dim) {
          var scale = Math.min(1, dim / Math.max(w, h));
          var cw = Math.max(1, Math.round(w * scale));
          var ch = Math.max(1, Math.round(h * scale));
          var canvas = document.createElement("canvas");
          canvas.width = cw; canvas.height = ch;
          var ctx = canvas.getContext("2d");
          if (!ctx) { reject(new Error("canvas")); return; }
          ctx.fillStyle = "#ffffff";
          ctx.fillRect(0, 0, cw, ch);
          try { ctx.drawImage(img, 0, 0, cw, ch); } catch (e) { reject(e); return; }
          var q = 0.9;
          function tryQ() {
            canvas.toBlob(function (blob) {
              if (!blob) { reject(new Error("blob")); return; }
              if (blob.size <= maxBytes) { resolve(blob); return; }
              if (q > 0.45) { q -= 0.08; tryQ(); return; }
              if (cw > 96 && ch > 96) { attempt(Math.round(dim * 0.8)); return; }
              resolve(blob);
            }, "image/jpeg", q);
          }
          tryQ();
        }
        attempt(Math.max(1, maxSide));
      });
    });
  }
  function updateSwatch(hex) {
    var sw = document.querySelectorAll("#lpSwatches i");
    var h = normHex(hex);
    for (var i = 0; i < sw.length; i++) {
      sw[i].classList.toggle("on", normHex(sw[i].getAttribute("data-color")) === h);
    }
  }
  function lpPreviewStripes() {
    var p = $("lpPreview");
    if (p && $("lpStripes")) { p.classList.toggle("stripes-on", !!$("lpStripes").checked); }
  }
  function lpUpdatePreviewText() {
    var u = $("lpUser") ? $("lpUser").value.replace(/^\s+|\s+$/g, "") : "";
    var m = $("lpMate") ? $("lpMate").value.replace(/^\s+|\s+$/g, "") : "";
    fillWelcome($("lpPreviewWelcome"), u || "____", m || "____");
    lpPreviewStripes();
  }
  function fillLoginAdmin() {
    var cu = $("lpColor");
    if (!cu) { return; }
    loginCfg.theme = normHex(loginCfg.theme) || DEFAULT_CFG.theme;
    cu.value = loginCfg.theme.toLowerCase();
    $("lpColorHex").value = loginCfg.theme;
    $("lpUser").value = loginCfg.user;
    $("lpMate").value = loginCfg.mate;
    $("lpHint").value = loginCfg.hint1 + (loginCfg.hint2 ? ("\n" + loginCfg.hint2) : "");
    $("lpStripes").checked = !!loginCfg.stripes;
    updateSwatch(loginCfg.theme);
    updateLoginPreviewTheme(loginCfg.theme);
    lpUpdatePreviewText();
    setAvatar(!!loginCfg.has_avatar, false);
    setLoginBg(!!loginCfg.has_bg, false);
  }
  function applyLoginCfg(cfg) {
    if (!cfg) { return; }
    loginCfg.user = cfg.user || DEFAULT_CFG.user;
    loginCfg.mate = cfg.mate || DEFAULT_CFG.mate;
    loginCfg.hint1 = cfg.hint1 || DEFAULT_CFG.hint1;
    loginCfg.hint2 = (typeof cfg.hint2 === "string") ? cfg.hint2 : DEFAULT_CFG.hint2;
    loginCfg.theme = normHex(cfg.theme) || DEFAULT_CFG.theme;
    loginCfg.stripes = cfg.stripes !== false;
    applyTheme(loginCfg.theme);
    var ll = $("loginLeft");
    if (ll) { ll.classList.toggle("stripes-on", loginCfg.stripes); }
    fillWelcome($("loginWelcome"), loginCfg.user, loginCfg.mate);
    fillHint($("loginHint"), loginCfg.hint1, loginCfg.hint2);
    loginCfg.has_bg = !!cfg.has_bg;
    avatarTs = Date.now();
    bgTs = Date.now();
    setAvatar(!!cfg.has_avatar, false);
    setLoginBg(!!cfg.has_bg, false);
    fillLoginAdmin();
  }
  function loadLoginCfg() {
    return fetch("/loginpage/config", { cache: "no-store" }).then(function (res) { return res.json(); }).then(function (r) {
      if (r && r.result === "success") { applyLoginCfg(r); }
      return r;
    }).catch(function () { return null; });
  }

  /* ---------- login / logout ---------- */
  function setMeta(m) {
    if (!m) { return; }
    if (m.version) { meta.version = m.version; }
    if (m.project) { meta.project = m.project; }
    if (m.banner) { meta.banner = m.banner; }
    var av = $("aboutVersion"); if (av) { av.textContent = "v" + meta.version; }
    var lp = $("loginProject"); if (lp) { lp.href = meta.project; }
    var ap = $("aboutProject"); if (ap) { ap.href = meta.project; ap.textContent = "GitHub"; }
    var ai = $("aboutIssues"); if (ai) { ai.href = meta.project.replace(/\/+$/, "") + "/issues"; }
    var al = $("aboutLicense"); if (al) { al.href = meta.project.replace(/\/+$/, "") + "/blob/main/LICENSE"; }
    var sp = $("sideProject"); if (sp) { sp.href = meta.project; }
    var fp = $("footProject"); if (fp) { fp.href = meta.project; }
  }

  function normalizeVersion(s) {
    var v = String(s == null ? "" : s).trim();
    if (v.charAt(0) === "v" || v.charAt(0) === "V") { v = v.slice(1); }
    var m = v.match(/^[0-9A-Za-z._-]+/);
    return m ? m[0] : "";
  }

  function loadLatestVersion(force) {
    var el = $("aboutLatest");
    if (!el) { return Promise.resolve(); }
    if (latestVersionLoaded && !force) { return Promise.resolve(); }
    el.textContent = "获取中...";
    return fetch(VERSION_URL, { cache: "no-store" }).then(function (res) {
      if (!res.ok) { throw new Error("http " + res.status); }
      return res.text();
    }).then(function (txt) {
      var v = normalizeVersion(txt);
      if (!v) { throw new Error("empty"); }
      el.textContent = "v" + v;
      latestVersionLoaded = true;
    }).catch(function () {
      el.textContent = "获取失败";
    });
  }

  /* ---------- device auto update (z39webd ota.sh) ---------- */
  var UPDATE_STATE_TEXT = {
    idle: "空闲", checking: "正在检查更新...", up_to_date: "已是最新版本",
    no_link: "发现新版本，但版本文件缺少更新链接", started: "正在执行更新脚本...",
    done: "更新完成", failed: "更新失败"
  };
  var UPDATE_MSG_TEXT = {
    https_requires_wget: "设备缺少 wget/curl，无法访问 HTTPS 更新源",
    dns_failed: "解析更新服务器失败", connect_failed: "连接更新服务器失败",
    http_error: "更新服务器返回错误", timeout: "下载超时", too_big: "更新文件过大",
    unsupported_url: "更新链接格式不支持", missing_update_link: "版本文件缺少更新链接",
    empty_version_file: "版本文件为空", invalid_version_file: "版本文件格式错误",
    invalid_update_script: "更新脚本内容无效", write_script_failed: "写入更新脚本失败",
    spawn_failed: "启动更新脚本失败", ota_no_result: "更新脚本未返回结果",
    download_failed: "下载失败", missing_new_version: "缺少目标版本号",
    unknown_install_mode: "未识别的安装方式", invalid_blob_archive: "更新包无效",
    restart_failed: "重启 z39webd 失败", extract_blob_failed: "解压更新包失败",
    replace_blob_failed: "替换更新包失败", blob_size_mismatch: "更新包写入不完整",
    invalid_webd_binary: "下载的 z39webd 无效", install_binary_failed: "安装 z39webd 失败",
    empty_installer_archive: "下载的安装包为空", download_script_failed: "下载更新脚本失败"
  };
  function updateMsgText(code) {
    var c = String(code || "");
    return UPDATE_MSG_TEXT[c] || c;
  }
  function stopUpdatePoll() {
    if (state.updateTimer) { clearInterval(state.updateTimer); state.updateTimer = null; }
  }
  function refreshUpdate() {
    var stEl = $("aboutUpdate");
    if (!stEl) { return Promise.resolve(); }
    return api("/update/status").then(function (r) {
      if (!r || r.result !== "success") { return; }
      if (r.latest && $("aboutLatest")) { $("aboutLatest").textContent = "v" + r.latest; }
      var txt = UPDATE_STATE_TEXT[r.state] || r.state || "--";
      if (r.message) { txt += "：" + updateMsgText(r.message); }
      if (r.ota_result && r.ota_result !== "ok" && r.message !== "ota_no_result") {
        txt += "（" + updateMsgText(String(r.ota_result).replace(/^fail:\s*/, "")) + "）";
      }
      stEl.textContent = txt;
      var lg = $("aboutUpdateLog");
      var row = $("rowUpdateLog");
      if (lg && row) {
        var log = String(r.log || "").replace(/\s+$/, "");
        if (log) { lg.textContent = log; row.style.display = ""; }
        else { lg.textContent = "--"; row.style.display = "none"; }
      }
      if (r.state === "checking" || r.state === "started") {
        if (!state.updateTimer) { state.updateTimer = setInterval(refreshUpdate, 1500); }
      } else {
        stopUpdatePoll();
      }
      return r;
    }).catch(function () {});
  }
  $("btnUpdateCheck").addEventListener("click", function () {
    var btn = this;
    btn.disabled = true;
    api("/update/check", {}).then(function (r) {
      if (r && r.result === "success") { toast("已开始检查更新"); refreshUpdate(); }
      else if (r && r.error === "busy") { toast("更新正在进行中"); refreshUpdate(); }
      else { toast(errText(r)); }
    }).catch(function (e) { if (!e.authLost) { toast("触发更新检查失败"); } }).then(function () {
      btn.disabled = false;
    });
  });

  /* ZTE-style login failure counting: 5 attempts, then locked for 300 s with
   * the remaining time shown above the password field. */
  var loginLockTimer = null;
  var loginLocked = false;

  function stopLoginLockWatch() {
    if (loginLockTimer) { clearInterval(loginLockTimer); loginLockTimer = null; }
  }
  function fmtLockTime(sec) {
    sec = Math.max(0, Math.floor(sec || 0));
    var m = Math.floor(sec / 60), s = sec % 60;
    return (m < 10 ? "0" : "") + m + ":" + (s < 10 ? "0" : "") + s;
  }
  function pollLoginLock() {
    fetch("/auth/status", { cache: "no-store" }).then(function (res) { return res.json(); }).then(function (r) {
      if (!r || r.result !== "success") { return; }
      if (r.locked && r.lock_remaining > 0) {
        loginLocked = true;
        $("loginLock").classList.remove("hidden");
        $("loginLockTime").textContent = fmtLockTime(r.lock_remaining);
      } else {
        loginLocked = false;
        $("loginLock").classList.add("hidden");
        stopLoginLockWatch();
      }
    }).catch(function () {});
  }
  function applyLoginLock(r) {
    if (r && r.locked && r.lock_remaining > 0) {
      loginLocked = true;
      $("loginLock").classList.remove("hidden");
      $("loginLockTime").textContent = fmtLockTime(r.lock_remaining);
      if (!loginLockTimer) { loginLockTimer = setInterval(pollLoginLock, 1000); }
    } else if (r && (typeof r.locked !== "undefined" || typeof r.attempts_left !== "undefined")) {
      loginLocked = false;
      $("loginLock").classList.add("hidden");
      stopLoginLockWatch();
    }
  }

  function showLogin(msg) {
    stopSessionWatch();
    stopLoginLockWatch();
    stopNeighborPolling();
    appView.classList.add("hidden");
    loginView.classList.remove("hidden");
    $("loginError").textContent = msg || "";
    setTimeout(function () { $("loginPassword").focus(); }, 50);
  }

  function showApp() {
    stopLoginLockWatch();
    loginLocked = false;
    loginView.classList.add("hidden");
    appView.classList.remove("hidden");
    switchTab(state.tab || "baseband", true);
    probeCapability();
    startSessionWatch();
  }

  $("loginForm").addEventListener("submit", function (e) {
    e.preventDefault();
    if (loginLocked) {
      alertDialog("提示", "您的账户已被锁定。\n请稍后再试。").then(function () {
        setTimeout(function () { $("loginPassword").focus(); }, 50);
      });
      return;
    }
    var pwd = $("loginPassword").value;
    if (!pwd) { $("loginError").textContent = "请输入密码"; return; }
    $("loginBtn").disabled = true;
    $("loginError").textContent = "";
    fetch("/auth/login", {
      method: "POST",
      headers: { "Content-Type": "application/x-www-form-urlencoded" },
      body: encodeForm({ password: pwd })
    }).then(function (res) { return res.json(); }).then(function (r) {
      if (r && r.result === "success") {
        $("loginPassword").value = "";
        showApp();
      } else if (r && r.error === "account_locked") {
        $("loginPassword").value = "";
        applyLoginLock(r);
        alertDialog("提示", "您的账户已被锁定。\n请稍后再试。").then(function () {
          setTimeout(function () { $("loginPassword").focus(); }, 50);
        });
      } else if (r && r.error === "invalid_password" && typeof r.attempts_left === "number") {
        $("loginPassword").value = "";
        applyLoginLock(r);
        var failMsg = r.locked ? "您已经输错5次。请5分钟后再试。" :
          ("密码不正确！\n您的剩余尝试次数：" + r.attempts_left + "。");
        alertDialog("提示", failMsg).then(function () {
          setTimeout(function () { $("loginPassword").focus(); }, 50);
        });
      } else {
        $("loginError").textContent = errText(r);
      }
    }).catch(function () {
      $("loginError").textContent = "无法连接设备 :39 端口";
    }).then(function () {
      $("loginBtn").disabled = false;
    });
  });

  $("btnLogout").addEventListener("click", function () {
    sessionManualLogout = true;
    stopSessionWatch();
    api("/auth/logout", {}).then(function () {
      stopNeighborPolling();
      stopRemotePoll();
      showLogin("已退出登录");
    }).catch(function () {
      showLogin("");
    });
  });

  /* ---------- tabs ---------- */
  function switchTab(name, force) {
    if (!force && state.tab === name) { return; }
    if (name !== "remote") { stopRemotePoll(); }
    if (name !== "about") { stopUpdatePoll(); }
    state.tab = name;
    var tabs = document.querySelectorAll("#tabs .tab");
    for (var i = 0; i < tabs.length; i++) {
      tabs[i].classList.toggle("active", tabs[i].getAttribute("data-tab") === name);
    }
    var panels = document.querySelectorAll(".panel");
    for (var j = 0; j < panels.length; j++) {
      panels[j].classList.toggle("active", panels[j].id === "panel-" + name);
    }
    var pt = $("pageTitle");
    if (pt) {
      pt.textContent = { baseband: "模组设置", band: "频段锁定", cell: "小区锁定", debug: "命令调试", nic: "网卡配置", fota: "升级控制", remote: "远控配置", loginpage: "登录页管理", about: "关于" }[name] || "";
    }
    if (name === "baseband") { refreshBaseband(); }
    if (name === "band") { refreshBand(); }
    if (name === "cell") { refreshCell(); loadNeighbors(false); }
    if (name === "nic") { refreshNic(); }
    if (name === "fota") { refreshFota(); }
    if (name === "remote") { refreshRemote(); }
    if (name === "loginpage") { loadLoginCfg(); }
    if (name === "about") { loadLatestVersion(false); refreshUpdate(); }
  }
  $("tabs").addEventListener("click", function (e) {
    var btn = e.target.closest ? e.target.closest(".tab") : null;
    if (btn) { switchTab(btn.getAttribute("data-tab")); }
  });
  $("btnRefreshAll").addEventListener("click", function () {
    if (state.tab === "baseband") { refreshBaseband(true); }
    else if (state.tab === "band") { refreshBand(); }
    else if (state.tab === "cell") { refreshCell(); loadNeighbors(false); }
    else if (state.tab === "nic") { refreshNic(); }
    else if (state.tab === "fota") { refreshFota(true); }
    else if (state.tab === "remote") { refreshRemote(true); }
    else if (state.tab === "debug") { toast("命令调试页无需刷新"); }
    else if (state.tab === "loginpage") { loadLoginCfg().then(function () { toast("已刷新"); }); }
    else if (state.tab === "about") { loadLatestVersion(true).then(function () { refreshUpdate(); toast("已刷新"); }); }
    else { toast("当前页面无需刷新"); }
  });

  /* ---------- baseband / 模组设置 ---------- */
  function rawMac(v) {
    return String(v || "").toUpperCase().replace(/[^0-9A-F]/g, "").slice(0, 12);
  }
  function formatMac(v) {
    var m = rawMac(v);
    return m.replace(/(.{2})(?=.)/g, "$1:");
  }
  function bbMsg(text, ok) {
    var el = $("basebandMsg");
    if (!el) { return; }
    el.textContent = text || "";
    el.className = "msg " + (ok ? "ok" : "err");
  }
  function basebandErrText(r) {
    var code = r && r.error ? String(r.error) : "";
    if (code === "invalid_sn") { return "SN必须为14-32位字母或数字"; }
    if (code === "invalid_imei") { return "IMEI必须为15位数字"; }
    if (code === "invalid_wifi_mac" || code === "invalid_lan_mac" || code === "invalid_mac") { return "MAC地址必须为12位十六进制"; }
    if (code === "invalid_ttl") { return "TTL 必须为 1-255 的数字"; }
    if (code === "invalid_port") { return "端口必须为 1-65535 的数字"; }
    if (code === "invalid_adbd" || code === "invalid_tcp") { return "开关参数无效"; }
    if (code === "not_login") { return "登录状态失效，请重新登录"; }
    return "操作失败";
  }
  function refreshBaseband(showOk) {
    if (showOk !== false) { bbMsg("正在读取...", true); }
    refreshAdbd();
    return api("/baseband/status").then(function (r) {
      if (!r || r.result !== "success") { bbMsg(basebandErrText(r), false); return; }
      state.baseband = {
        sn: r.sn || "", imei: r.imei || "",
        wifi_mac: rawMac(r.wifi_mac || ""), lan_mac: rawMac(r.lan_mac || "")
      };
      $("inSn").value = state.baseband.sn;
      $("inImei").value = state.baseband.imei;
      $("inWifiMac").value = formatMac(state.baseband.wifi_mac);
      $("inLanMac").value = formatMac(state.baseband.lan_mac);
      if (showOk !== false) { bbMsg("读取成功", true); }
    }).catch(function (e) { if (!e.authLost) { bbMsg("操作失败", false); } });
  }
  function saveBaseband() {
    var sn = String($("inSn").value || "").replace(/^\s+|\s+$/g, "");
    var imei = String($("inImei").value || "").replace(/^\s+|\s+$/g, "");
    var wifiMac = rawMac($("inWifiMac").value);
    var lanMac = rawMac($("inLanMac").value);
    var orig = state.baseband || { sn: "", imei: "", wifi_mac: "", lan_mac: "" };
    var steps = [];
    if (sn !== orig.sn) {
      if (!/^[0-9A-Za-z]{14,32}$/.test(sn)) { bbMsg("SN必须为14-32位字母或数字", false); return; }
      steps.push({ kind: "sn", path: "/baseband/set_sn", payload: { sn: sn }, value: sn });
    }
    if (imei !== orig.imei) {
      if (!/^\d{15}$/.test(imei)) { bbMsg("IMEI必须为15位数字", false); return; }
      steps.push({ kind: "imei", path: "/baseband/set_imei", payload: { imei: imei }, value: imei });
    }
    if (wifiMac !== orig.wifi_mac) {
      if (!/^[0-9A-F]{12}$/.test(wifiMac)) { bbMsg("MAC地址必须为12位十六进制", false); return; }
      steps.push({ kind: "wifi_mac", path: "/baseband/set_wifi_mac", payload: { wifi_mac: wifiMac }, value: wifiMac });
    }
    if (lanMac !== orig.lan_mac) {
      if (!/^[0-9A-F]{12}$/.test(lanMac)) { bbMsg("MAC地址必须为12位十六进制", false); return; }
      steps.push({ kind: "lan_mac", path: "/baseband/set_lan_mac", payload: { lan_mac: lanMac }, value: lanMac });
    }
    if (!steps.length) { bbMsg("内容未修改", true); return; }
    bbMsg("正在保存...", true);
    (function next(i) {
      if (i >= steps.length) {
        bbMsg("保存成功，请重启设备生效", true);
        refreshBaseband(false);
        return;
      }
      var step = steps[i];
      api(step.path, step.payload).then(function (r) {
        if (r && r.result === "success") {
          state.baseband[step.kind] = step.value;
          next(i + 1);
        } else {
          bbMsg(basebandErrText(r), false);
        }
      }).catch(function (e) { if (!e.authLost) { bbMsg("操作失败", false); } });
    })(0);
  }
  function rebootDevice() {
    confirmDialog("确认重启设备", "设备将立即重启，当前连接会断开，是否继续？").then(function (ok) {
      if (!ok) { return; }
      bbMsg("正在重启设备...", true);
      api("/debug/shell", { cmd: "reboot" }).then(function (r) {
        if (!r || r.result !== "success") { bbMsg("操作失败", false); }
      }).catch(function (e) { if (!e.authLost) { bbMsg("操作失败", false); } });
    });
  }
  $("btnBasebandRead").addEventListener("click", function () { refreshBaseband(true); });
  $("btnBasebandSave").addEventListener("click", saveBaseband);
  $("btnBasebandReboot").addEventListener("click", rebootDevice);
  function loadTtl() {
    api("/ttl/status").then(function (r) {
      var row = $("ttlRow");
      if (r && r.result === "success" && r.ttl >= 1) {
        var sel = $("inTtl");
        if (sel) {
          var v = String(r.ttl), found = false;
          for (var i = 0; i < sel.options.length; i++) { if (sel.options[i].value === v) { found = true; break; } }
          if (!found) {
            var op = document.createElement("option");
            op.value = v; op.textContent = v;
            sel.appendChild(op);
          }
          sel.value = v;
        }
        if (row) { row.style.display = ""; }
      } else if (row) { row.style.display = "none"; }
    }).catch(function () {});
  }
  function applyTtl() {
    var v = parseInt($("inTtl").value, 10);
    var msg = $("ttlMsg");
    if (!(v >= 1 && v <= 255)) { if (msg) { msg.textContent = "TTL 必须为 1-255 的数字"; msg.className = "msg err"; } return; }
    api("/ttl/set", { ttl: v }).then(function (r) {
      if (r && r.result === "success") {
        if (msg) { msg.textContent = "TTL 已设置为 " + r.ttl; msg.className = "msg ok"; }
      } else if (msg) { msg.textContent = basebandErrText(r); msg.className = "msg err"; }
    }).catch(function (e) { if (!e.authLost && msg) { msg.textContent = "操作失败"; msg.className = "msg err"; } });
  }
  $("btnTtlApply").addEventListener("click", applyTtl);
  loadTtl();

  /* ---------- adbd control (in 模组设置) ---------- */
  function adbdMsg(text, ok) {
    var el = $("adbdMsg");
    if (!el) { return; }
    el.textContent = text || "";
    el.className = "msg " + (ok ? "ok" : "err");
  }
  function syncAdbdPort() {
    var on = $("adbdTcp") && $("adbdTcp").value === "1";
    var inp = $("adbdPort");
    if (!inp) { return; }
    inp.disabled = !on;
    inp.style.opacity = on ? "" : "0.55";
  }
  function applyAdbd(r) {
    var st = $("adbdStatus");
    if (st) { st.textContent = r.adbd ? "运行中" : "未运行"; }
    if ($("adbdEnable")) { $("adbdEnable").value = r.adbd ? "1" : "0"; }
    if ($("adbdTcp")) { $("adbdTcp").value = r.tcp_enabled ? "1" : "0"; }
    if (r.tcp_enabled && r.tcp_port) { $("adbdPort").value = r.tcp_port; }
    else if (!$("adbdPort").value) { $("adbdPort").value = "5555"; }
    syncAdbdPort();
  }
  function refreshAdbd() {
    return api("/adbd/status").then(function (r) {
      if (r && r.result === "success") { applyAdbd(r); }
    }).catch(function () {});
  }
  function saveAdbd() {
    var adbd = $("adbdEnable").value === "1" ? 1 : 0;
    var tcp = $("adbdTcp").value === "1" ? 1 : 0;
    var portStr = String($("adbdPort").value || "").replace(/^\s+|\s+$/g, "");
    var pv = 0;
    if (tcp) {
      if (!/^[0-9]{1,5}$/.test(portStr)) { adbdMsg("端口必须为 1-65535 的数字", false); return; }
      pv = parseInt(portStr, 10);
      if (!(pv >= 1 && pv <= 65535)) { adbdMsg("端口必须为 1-65535 的数字", false); return; }
    }
    $("btnAdbdApply").disabled = true;
    api("/adbd/set", { adbd: adbd, tcp: tcp, port: tcp ? pv : "" }).then(function (r) {
      if (r && r.result === "success") {
        applyAdbd(r);
        adbdMsg(r.changed ? "设置已应用" : "内容未修改", true);
        setTimeout(refreshAdbd, 600);
      } else {
        adbdMsg(basebandErrText(r), false);
      }
    }).catch(function (e) { if (!e.authLost) { adbdMsg("操作失败", false); } }).then(function () {
      $("btnAdbdApply").disabled = false;
    });
  }
  $("btnAdbdApply").addEventListener("click", saveAdbd);
  $("adbdTcp").addEventListener("change", syncAdbdPort);
  syncAdbdPort();

  function bindMacFormat(id) {
    var el = $(id);
    if (!el) { return; }
    var fmt = function () { el.value = formatMac(el.value); };
    el.addEventListener("input", fmt);
    el.addEventListener("blur", fmt);
  }
  bindMacFormat("inWifiMac");
  bindMacFormat("inLanMac");

  /* ---------- band lock / 频段锁定 ---------- */
  function parseBandList(s) {
    var arr = String(s || "").split(",");
    var out = [];
    for (var i = 0; i < arr.length; i++) {
      var t = arr[i].replace(/^\s+|\s+$/g, "");
      if (t) { out.push(t.toUpperCase()); }
    }
    return out;
  }
  function formatReside(v) {
    var s = String(v == null ? "" : v).replace(/^\s+|\s+$/g, "");
    if (!s) { return "--"; }
    var parts = s.split(",");
    if (parts.length >= 2) {
      if (parts[0] === "3") {
        if (parts[1] === "255") { return "无有效驻留频段"; }
        return "B" + parts[1];
      }
      return "非LTE模式 (" + parts[0] + ")";
    }
    if (s === "0") { return "--"; }
    return s;
  }
  function renderBandChips() {
    var sup = parseBandList(state.band.support);
    var locked = parseBandList(state.band.locked);
    var box = $("bandList");
    box.innerHTML = "";
    if (!sup.length) { box.innerHTML = "<span class=\"muted\">未读取到支持的频段</span>"; return; }
    sup.forEach(function (b) {
      var label = document.createElement("label");
      label.className = "chip" + (locked.indexOf(b) >= 0 ? " checked" : "");
      var cb = document.createElement("input");
      cb.type = "checkbox";
      cb.value = b;
      cb.checked = locked.indexOf(b) >= 0;
      cb.addEventListener("change", function () { label.classList.toggle("checked", cb.checked); });
      label.appendChild(cb);
      label.appendChild(document.createTextNode(b));
      box.appendChild(label);
    });
  }
  function refreshBand() {
    return api("/band/status").then(function (r) {
      if (!r || r.result !== "success") { toast(errText(r), "error"); return; }
      state.band = { support: r.support || "", locked: r.locked || "", reside: r.reside || "" };
      var locked = parseBandList(state.band.locked);
      $("bandReside").textContent = formatReside(state.band.reside);
      $("bandLocked").textContent = locked.length ? locked.join(", ") : "未锁定";
      renderBandChips();
    }).catch(function (e) { if (!e.authLost) { toast("获取频段信息失败", "error"); } });
  }
  $("bandApply").addEventListener("click", function () {
    var cbs = document.querySelectorAll("#bandList input[type=checkbox]:checked");
    var list = [];
    for (var i = 0; i < cbs.length; i++) { list.push(cbs[i].value); }
    if (!list.length) { toast("请至少选择一个频段", "warn"); return; }
    confirmDialog("确认锁定频段", "将锁定频段：" + list.join(", ") + "\n提交后会复位模组，网络将短暂中断，是否继续？").then(function (ok) {
      if (!ok) { return; }
      var btn = $("bandApply");
      btn.disabled = true;
      setBusy(true, "正在锁定...");
      api("/band/set_lock", { band_list: list.join(",") }).then(function (r) {
        if (r && r.result === "success") { toast("频段锁定成功", "success"); refreshBand(); }
        else { toast(errText(r), "error"); }
      }).catch(function (e) { if (!e.authLost) { toast("频段锁定失败", "error"); } })
        .then(function () { setBusy(false); btn.disabled = false; });
    });
  });

  /* ---------- cell lock / 小区锁定 ---------- */
  function renderCellStatus(s) {
    state.cell.status = s;
    $("cellArfcn").textContent = s.arfcn || "--";
    $("cellPci").textContent = s.pci || "--";
    $("cellBand").textContent = s.band ? ("B" + s.band) : "--";
    var stateStr = String(s.cell_lock_state || "");
    $("cellLockState").textContent = stateStr === "1" ? "已锁定" : (stateStr === "0" ? "未锁定" : "--");
    var p = String(s.cell_lock_set || "").split(",");
    var la = p[0] || "";
    var lp = p.length > 1 ? p[1] : "";
    if (lp === "65535") { lp = ""; }
    $("cellLockedArfcn").textContent = la || "--";
    $("cellLockedPci").textContent = lp || "--";
  }
  function refreshCell() {
    return api("/cell/status").then(function (r) {
      if (!r || r.result !== "success") { toast(errText(r), "error"); return; }
      renderCellStatus(r);
    }).catch(function (e) { if (!e.authLost) { toast("获取小区状态失败", "error"); } });
  }
  function fillCellForm(arfcn, pci, action) {
    if (typeof arfcn !== "undefined") { $("cellArfcnIn").value = arfcn; }
    if (typeof pci !== "undefined") { $("cellPciIn").value = pci; }
    if (typeof action !== "undefined") { $("cellLockAction").value = action; }
  }
  $("cellRestore").addEventListener("click", function () {
    var s = state.cell.status;
    if (!s) { toast("获取小区锁定信息失败", "error"); return; }
    var stateStr = String(s.cell_lock_state || "");
    var p = String(s.cell_lock_set || "").split(",");
    var la = p[0] || "";
    var lp = p.length > 1 ? p[1] : "";
    if (lp === "65535") { lp = ""; }
    if (stateStr === "1") {
      fillCellForm(la, lp, "1");
    } else {
      fillCellForm("", "", "0");
    }
    toast("已还原为当前设置");
  });
  $("cellApply").addEventListener("click", function () {
    var action = $("cellLockAction").value;
    var arfcn = $("cellArfcnIn").value.replace(/^\s+|\s+$/g, "");
    var pci = $("cellPciIn").value.replace(/^\s+|\s+$/g, "");
    if (action === "1") {
      if (!/^\d{1,6}$/.test(arfcn)) { toast("锁定操作需要输入频点，小区ID可选", "warn"); return; }
      if (pci && !/^\d{1,3}$/.test(pci)) { toast("请输入正确小区ID", "warn"); return; }
    }
    var desc = action === "1" ? ("锁定频点 " + arfcn + (pci ? (" / 小区 " + pci) : "")) : "解锁小区锁定";
    confirmDialog("确认小区锁定", desc + "\n提交后会复位模组，网络会短暂中断，是否继续？").then(function (ok) {
      if (!ok) { return; }
      var btn = $("cellApply");
      btn.disabled = true;
      setBusy(true, "正在提交...");
      api("/cell/set_lock", { lc: action, arfcn: action === "1" ? arfcn : "", pci: action === "1" ? pci : "" }).then(function (r) {
        if (r && r.result === "success") { toast("小区锁定设置成功", "success"); refreshCell(); }
        else { toast(errText(r), "error"); }
      }).catch(function (e) { if (!e.authLost) { toast("小区锁定设置失败", "error"); } })
        .then(function () { setBusy(false); btn.disabled = false; });
    });
  });

  function stopNeighborPolling() {
    if (state.cell.neighborsTimer) { clearTimeout(state.cell.neighborsTimer); state.cell.neighborsTimer = null; }
    state.cell.neighborsRunning = false;
  }
  function renderNbStatus(text) {
    var body = $("nbBody");
    if (!body) { return; }
    body.innerHTML = "";
    var tr = document.createElement("tr");
    var td = document.createElement("td");
    td.colSpan = 6;
    td.className = "muted center";
    td.textContent = text || "--";
    tr.appendChild(td);
    body.appendChild(tr);
  }
  function renderNeighbors(cells) {
    state.cell.neighborsCells = cells || [];
    var body = $("nbBody");
    body.innerHTML = "";
    if (!cells || !cells.length) { renderNbStatus("暂无附近小区信息"); return; }
    var cur = state.cell.status || {};
    cells.forEach(function (c) {
      var serving = false;
      if (cur.ci && c.ci && String(c.ci) === String(cur.ci)) { serving = true; }
      else if (c.arfcn && c.pci && String(c.arfcn) === String(cur.arfcn) && String(c.pci) === String(cur.pci)) { serving = true; }
      var tr = document.createElement("tr");
      var vals = [
        (c.band ? ("B" + c.band) : "--") + (serving ? " (当前)" : ""),
        c.arfcn || "--", c.pci || "--", c.ci || "--",
        c.rsrp ? (c.rsrp + " dBm") : "--"
      ];
      vals.forEach(function (v) {
        var td = document.createElement("td");
        td.textContent = v;
        tr.appendChild(td);
      });
      var tdBtn = document.createElement("td");
      var btn = document.createElement("button");
      btn.type = "button";
      btn.className = "btn primary sm";
      btn.textContent = "选择";
      btn.addEventListener("click", function () {
        fillCellForm(c.arfcn || "", c.pci || "", "1");
        toast("已填入锁定频点与小区");
      });
      tdBtn.appendChild(btn);
      tr.appendChild(tdBtn);
      body.appendChild(tr);
    });
  }
  function neighborPoll() {
    if (!state.cell.neighborsRunning) { return; }
    if (state.cell.neighborsTries >= 40) {
      stopNeighborPolling();
      renderNbStatus("暂无附近小区信息");
      return;
    }
    state.cell.neighborsTries++;
    api("/cell/neighbors").then(function (r) {
      if (!state.cell.neighborsRunning) { return; }
      if (r && r.result === "success") {
        if (r.cells && r.cells.length) { stopNeighborPolling(); renderNeighbors(r.cells); return; }
        if (r.scanning) {
          var el = Number(r.elapsed || 0);
          var avg = Number(r.avg || 0);
          var txt = "正在搜索附近小区...";
          if (avg > 0 && avg > el) { txt += "（预计还需约 " + (avg - el) + " 秒）"; }
          else { txt += "（已用 " + el + " 秒）"; }
          renderNbStatus(txt);
          state.cell.neighborsTimer = setTimeout(neighborPoll, 2000);
        } else {
          stopNeighborPolling();
          renderNbStatus("暂无附近小区信息");
        }
      } else {
        state.cell.neighborsTimer = setTimeout(neighborPoll, 2000);
      }
    }).catch(function (e) {
      if (e.authLost) { stopNeighborPolling(); return; }
      state.cell.neighborsTimer = setTimeout(neighborPoll, 2000);
    });
  }
  function loadNeighbors(force) {
    stopNeighborPolling();
    if (force) {
      state.cell.neighborsRunning = true;
      state.cell.neighborsTries = 0;
      renderNbStatus("正在搜索附近小区...");
      api("/cell/neighbors?force=1").then(function (r) {
        if (!state.cell.neighborsRunning) { return; }
        if (!r || r.result !== "success") { stopNeighborPolling(); renderNbStatus("获取附近小区信息失败"); return; }
        if (r.cells && r.cells.length) { stopNeighborPolling(); renderNeighbors(r.cells); return; }
        if (r.scanning) {
          renderNbStatus("正在搜索附近小区...（已用 " + (r.elapsed || 0) + " 秒）");
          state.cell.neighborsTimer = setTimeout(neighborPoll, 2000);
        } else {
          stopNeighborPolling();
          renderNbStatus("暂无附近小区信息");
        }
      }).catch(function (e) {
        stopNeighborPolling();
        if (!e.authLost) { renderNbStatus("获取附近小区信息失败"); }
      });
    } else {
      api("/cell/neighbors").then(function (r) {
        if (!r || r.result !== "success") { renderNbStatus("点击“刷新”搜索附近小区"); return; }
        if (r.cells && r.cells.length) { renderNeighbors(r.cells); return; }
        if (r.scanning) {
          state.cell.neighborsRunning = true;
          state.cell.neighborsTries = 0;
          renderNbStatus("正在搜索附近小区...（已用 " + (r.elapsed || 0) + " 秒）");
          state.cell.neighborsTimer = setTimeout(neighborPoll, 2000);
        } else {
          renderNbStatus("点击“刷新”搜索附近小区");
        }
      }).catch(function () { renderNbStatus("点击“刷新”搜索附近小区"); });
    }
  }
  $("cellRefresh").addEventListener("click", function () {
    refreshCell();
    loadNeighbors(true);
  });

  /* ---------- debug / 命令调试 ---------- */
  var AT_FAVORITE = ["AT+CGEQOSRDP=1", "AT+BOARDNUM?", "AT+ZCARDSWITCH?"];
  var AT_QUICK = [
    "AT+CFUN?", "AT+CSQ", "AT+CEREG?", "AT+CGREG?", "AT+COPS?", "AT+CGDCONT?",
    "AT+CIMI", "AT+CPIN?", "AT+CGMR", "AT+ZEMSCI?", "AT+ZLTELC?", "AT+ZLTEBAND?", "AT+ZBAND?"
  ];
  var AT_EXT = [
    "AT+ZFLAG?", "AT+PLATFORM?", "AT+READIMEI?", "AT+SSID?", "AT+WIFIKEY?", "AT+USBMAC?",
    "AT+BATDET?", "AT+PHONEMODE?", "AT+ZMODE?", "AT+ZLANENABLE?", "AT+WDT?",
    "AT+WDTP?", "AT+ZCATMODE?", "AT+GPIO_DETECT?", "AT+IPR?"
  ];
  var SHELL_QUICK = [
    "date", "free", "df -h", "ps", "ifconfig", "route", "ip route", "ip addr show",
    "netstat -ltn", "cat /proc/uptime", "cat /proc/meminfo | head -5"
  ];
  function dbgMsg(text, ok) {
    var el = $("dbgMsg");
    if (!el) { return; }
    el.textContent = text || "";
    el.className = "msg " + (ok ? "ok" : "err");
  }
  function dbgQuickButtons(box, list) {
    box.innerHTML = "";
    list.forEach(function (cmd) {
      var b = document.createElement("button");
      b.type = "button";
      b.className = "chip small";
      b.textContent = cmd;
      b.setAttribute("data-cmd", cmd);
      box.appendChild(b);
    });
  }
  function renderDebugQuick() {
    var mode = $("dbgMode").value === "shell" ? "shell" : "at";
    if (mode === "at") {
      dbgQuickButtons($("dbgQuick"), AT_FAVORITE.concat(AT_QUICK));
      dbgQuickButtons($("dbgExclusive"), AT_EXT);
      $("dbgExclusiveRow").classList.remove("hidden");
    } else {
      dbgQuickButtons($("dbgQuick"), SHELL_QUICK);
      $("dbgExclusive").innerHTML = "";
      $("dbgExclusiveRow").classList.add("hidden");
    }
  }
  function appendDebug(cmd, r) {
    var out = String(r && r.output != null ? r.output : "");
    out = out.replace(/\r\n/g, "\n").replace(/\r/g, "\n").replace(/\n+$/, "");
    var block = "> " + cmd + "\n";
    if (out) { block += out + "\n"; }
    if (r && r.timeout) { block += "[执行超时，已终止]\n"; }
    if (r && r.truncated) { block += "[输出过长，已截断]\n"; }
    block += "\n";
    var el = $("dbgOut");
    el.textContent = el.textContent + block;
    el.scrollTop = el.scrollHeight;
  }
  function runDebug() {
    var mode = $("dbgMode").value === "shell" ? "shell" : "at";
    var cmd = String($("dbgInput").value || "").replace(/^\s+|\s+$/g, "");
    if (!cmd) { dbgMsg("请输入命令", false); return; }
    if (mode === "at") {
      if (!/^at/i.test(cmd) || /[\r\n]/.test(cmd)) { dbgMsg("请输入以 AT 开头的命令", false); return; }
      if (cmd.length > 60) { dbgMsg("命令过长", false); return; }
    } else if (cmd.length > 1024) {
      dbgMsg("命令过长", false); return;
    }
    dbgMsg("正在执行...", true);
    var btn = $("dbgExec");
    btn.disabled = true;
    api(mode === "at" ? "/debug/at" : "/debug/shell", { cmd: cmd }).then(function (r) {
      if (r && r.result === "success") { appendDebug(cmd, r); dbgMsg("执行完成", true); }
      else { dbgMsg(errText(r), false); }
    }).catch(function (e) {
      if (!e.authLost) { dbgMsg("执行失败", false); }
    }).then(function () { btn.disabled = false; });
  }
  function onQuickPick(e) {
    var btn = e.target.closest ? e.target.closest(".chip.small") : null;
    if (!btn) { return; }
    var cmd = btn.getAttribute("data-cmd") || btn.textContent;
    $("dbgInput").value = cmd;
    $("dbgInput").focus();
  }
  $("dbgMode").addEventListener("change", renderDebugQuick);
  $("dbgQuick").addEventListener("click", onQuickPick);
  $("dbgExclusive").addEventListener("click", onQuickPick);
  $("dbgExec").addEventListener("click", runDebug);
  $("dbgClear").addEventListener("click", function () {
    $("dbgOut").textContent = "";
    dbgMsg("", true);
  });

  /* ---------- NIC ---------- */
  function parseFuncs(s) {
    var arr = String(s || "").split(","), out = [];
    for (var i = 0; i < arr.length; i++) {
      var t = arr[i].replace(/^\s+|\s+$/g, "");
      if (t) { out.push(t); }
    }
    return out;
  }
  function funcsEqual(a, b) {
    var A = parseFuncs(a).sort(), B = parseFuncs(b).sort();
    if (A.length !== B.length) { return false; }
    for (var i = 0; i < A.length; i++) { if (A[i] !== B[i]) { return false; } }
    return true;
  }
  function normalizeNet(v) {
    v = String(v || "");
    return (v === "rndis" || v === "ecm" || v === "mbim") ? v : "rndis";
  }
  function isWindowsHost() {
    try {
      var p = (navigator.userAgentData && navigator.userAgentData.platform) || navigator.platform || "";
      return /win/i.test(p);
    } catch (e) { return false; }
  }
  function updateNetLabel() {
    var n = normalizeNet($("nicNet").value);
    $("nicNetLabel").textContent = "网卡（" + (NET_NAMES[n] || "RNDIS") + "）";
  }
  function setNicBoxes(c) {
    $("nicAdb").checked = !!c.adb;
    $("nicRndis").checked = !!c.rndis;
    $("nicDiag").checked = !!c.diag;
    $("nicSerial").checked = !!c.serial;
    $("nicAcm").checked = !!c.acm;
  }
  function readNicBoxes() {
    return {
      adb: $("nicAdb").checked, rndis: $("nicRndis").checked, diag: $("nicDiag").checked,
      serial: $("nicSerial").checked, acm: $("nicAcm").checked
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
  function applyNicModeDefaults() {
    var m = String($("nicMode").value || "1");
    var arr = MODE_DEFAULT_FUNCS[m] || [];
    setNicBoxes({
      adb: arr.indexOf("adb") >= 0, rndis: arr.indexOf("rndis") >= 0, diag: arr.indexOf("diag") >= 0,
      serial: arr.indexOf("serial") >= 0, acm: arr.indexOf("acm") >= 0
    });
  }

  function renderNic(r) {
    if (!r || r.result !== "success") { return; }
    state.nic.cur = r;
    state.nic.curMode = String(r.mode);
    state.nic.curFuncs = String(r.functions || "");
    state.nic.curNet = normalizeNet(r.net_type);
    state.nic.curNetNv = r.net_nv ? String(r.net_nv) : NET_NV[state.nic.curNet];
    var txt = MODE_NAMES[state.nic.curMode] || ("模式 " + state.nic.curMode);
    if (r.custom) { txt += "（自定义）"; }
    $("nicModeState").textContent = txt;
    $("nicMode").value = state.nic.curMode;
    $("nicNet").value = state.nic.curNet;
    updateNetLabel();
    var f = parseFuncs(state.nic.curFuncs);
    function has(n) { return f.indexOf(n) >= 0; }
    setNicBoxes({
      adb: has("adb"), rndis: has("rndis") || has("ecm") || has("mbim"),
      diag: has("diag"), serial: has("serial"), acm: has("acm")
    });
  }

  function refreshNic() {
    return api("/nic/adb").then(function (r) {
      if (r && r.result === "success") { renderNic(r); }
      else { toast(errText(r), "error"); }
    }).catch(function (e) { if (!e.authLost) { toast("获取网卡配置失败", "error"); } });
  }
  $("nicMode").addEventListener("change", applyNicModeDefaults);
  $("nicNet").addEventListener("change", updateNetLabel);

  function pollNic(token, wantMode, wantFuncs, wantNetNv, timeoutKey, pollMax, tries) {
    if (token !== state.nic.token) { return; }
    if (tries >= pollMax) {
      setBusy(false);
      $("nicApply").disabled = false;
      toast(timeoutKey === "lost" ? "已提交，但当前连接已断开，无法确认结果；可改用设备 Wi-Fi 访问或重新连接后刷新确认。" : "切换超时，请刷新页面确认状态", "warn");
      refreshNic();
      return;
    }
    setTimeout(function () {
      if (token !== state.nic.token) { return; }
      api("/nic/adb").then(function (r) {
        if (token !== state.nic.token) { return; }
        if (r && r.result === "success") {
          renderNic(r);
          if (String(r.mode) === wantMode && funcsEqual(r.functions, wantFuncs) && String(r.net_nv || "") === wantNetNv) {
            setBusy(false);
            $("nicApply").disabled = false;
            toast("切换成功", "success");
            return;
          }
        }
        pollNic(token, wantMode, wantFuncs, wantNetNv, timeoutKey, pollMax, tries + 1);
      }).catch(function (e) {
        if (e && e.authLost) { setBusy(false); $("nicApply").disabled = false; return; }
        pollNic(token, wantMode, wantFuncs, wantNetNv, timeoutKey, pollMax, tries + 1);
      });
    }, 800);
  }

  function submitNic(wantMode, wantNet, wantNetNv, c, wantFuncs) {
    var token = (state.nic.token || 0) + 1;
    state.nic.token = token;
    var curF = parseFuncs(state.nic.curFuncs);
    var curNetOn = curF.indexOf("rndis") >= 0 || curF.indexOf("ecm") >= 0 || curF.indexOf("mbim") >= 0;
    var netRemoved = curNetOn && !c.rndis;
    var netSwitch = c.rndis && (!curNetOn || wantNet !== state.nic.curNet);
    var riskyNet = wantNet === "mbim" || (wantNet === "ecm" && isWindowsHost());
    var timeoutKey = "normal";
    var pollMax = 40;
    if (netSwitch || netRemoved) {
      timeoutKey = "lost";
      pollMax = (netRemoved || (netSwitch && riskyNet)) ? 8 : 15;
    }
    $("nicApply").disabled = true;
    setBusy(true, "正在切换...");
    api("/nic/apply", {
      mode: wantMode, net: wantNet,
      adb: c.adb ? "1" : "0", rndis: c.rndis ? "1" : "0",
      diag: c.diag ? "1" : "0", serial: c.serial ? "1" : "0", acm: c.acm ? "1" : "0"
    }).then(function (r) {
      if (token !== state.nic.token) { return; }
      if (r && r.result === "success") {
        if (r.changed === false) {
          setBusy(false);
          $("nicApply").disabled = false;
          toast("设置未发生变化");
          refreshNic();
          return;
        }
        pollNic(token, wantMode, wantFuncs, wantNetNv, timeoutKey, pollMax, 0);
      } else {
        setBusy(false);
        $("nicApply").disabled = false;
        toast(errText(r), "error");
        refreshNic();
      }
    }).catch(function (e) {
      if (e && e.authLost) { setBusy(false); $("nicApply").disabled = false; return; }
      /* USB 重新枚举时连接会被重置，继续轮询确认 */
      pollNic(token, wantMode, wantFuncs, wantNetNv, timeoutKey, pollMax, 0);
    });
  }

  $("nicApply").addEventListener("click", function () {
    if (!state.nic.cur) { toast("请先刷新当前配置", "warn"); return; }
    var wantMode = String($("nicMode").value || "1");
    var wantNet = normalizeNet($("nicNet").value);
    var wantNetNv = NET_NV[wantNet];
    var c = readNicBoxes();
    var wantFuncs = buildFuncs(c, wantNet);
    if (!wantFuncs) { toast("请至少选择一项功能", "warn"); return; }
    if (wantMode === state.nic.curMode && funcsEqual(state.nic.curFuncs, wantFuncs) && wantNetNv === state.nic.curNetNv) {
      toast("设置未发生变化");
      return;
    }
    var curF = parseFuncs(state.nic.curFuncs);
    var curNetOn = curF.indexOf("rndis") >= 0 || curF.indexOf("ecm") >= 0 || curF.indexOf("mbim") >= 0;
    var curAdbOn = curF.indexOf("adb") >= 0;
    var netRemoved = curNetOn && !c.rndis;
    var netSwitch = c.rndis && (!curNetOn || wantNet !== state.nic.curNet);
    var tips = [];
    if (netRemoved) { tips.push("USB 网卡将关闭"); }
    if (curAdbOn && !c.adb) { tips.push("ADB 调试将关闭"); }
    if (netSwitch) {
      if (wantNet === "mbim") { tips.push("当前固件 MBIM 可能不可用（Windows 下设备报代码 43）"); }
      else if (wantNet === "ecm" && isWindowsHost()) { tips.push("ECM 在 Windows 下无驱动，USB 网卡将不可用"); }
    }
    if (tips.length) {
      confirmDialog("确认修改网卡配置", tips.join("；")).then(function (ok) {
        if (ok) { submitNic(wantMode, wantNet, wantNetNv, c, wantFuncs); }
        else { refreshNic(); }
      });
    } else {
      submitNic(wantMode, wantNet, wantNetNv, c, wantFuncs);
    }
  });

  /* ---------- login page management ---------- */
  $("lpColor").addEventListener("input", function () {
    var h = normHex(this.value);
    if (h) { $("lpColorHex").value = h; updateSwatch(h); updateLoginPreviewTheme(h); }
  });
  $("lpColorHex").addEventListener("input", function () {
    var h = normHex(this.value);
    if (h) { $("lpColor").value = h.toLowerCase(); updateSwatch(h); updateLoginPreviewTheme(h); }
  });
  $("lpColorHex").addEventListener("blur", function () {
    var h = normHex(this.value);
    this.value = h || loginCfg.theme;
    if (h) { $("lpColor").value = h.toLowerCase(); updateSwatch(h); updateLoginPreviewTheme(h); }
  });
  $("lpSwatches").addEventListener("click", function (e) {
    var t = e.target;
    if (t && t.tagName === "I") {
      var h = normHex(t.getAttribute("data-color"));
      if (h) {
        $("lpColor").value = h.toLowerCase();
        $("lpColorHex").value = h;
        updateSwatch(h);
        updateLoginPreviewTheme(h);
      }
    }
  });
  $("lpUser").addEventListener("input", lpUpdatePreviewText);
  $("lpMate").addEventListener("input", lpUpdatePreviewText);
  $("lpStripes").addEventListener("change", lpPreviewStripes);
  $("lpRefresh").addEventListener("click", function () {
    loadLoginCfg().then(function () { toast("已刷新"); });
  });
  function isImageFile(f) {
    return !!(f && (/^image\//.test(f.type || "") || /\.(png|jpe?g|webp|gif|bmp)$/i.test(f.name || "")));
  }
  $("lpAvatarPick").addEventListener("click", function () { $("lpAvatarFile").click(); });
  $("lpAvatarFile").addEventListener("change", function () {
    var f = this.files && this.files[0];
    var input = this;
    if (!f) { return; }
    if (!isImageFile(f)) { toast("仅支持图片文件", "warn"); input.value = ""; return; }
    setBusy(true, "正在压缩头像...");
    compressImage(f, 512, 180 * 1024).then(function (blob) {
      setBusy(true, "正在上传头像...");
      return fetch("/loginpage/avatar", {
        method: "POST",
        headers: { "Content-Type": "image/jpeg" },
        body: blob
      });
    }).then(function (res) { return res.json(); }).then(function (r) {
      setBusy(false); input.value = "";
      if (r && r.result === "success") { loginCfg.has_avatar = true; setAvatar(true, true); toast("头像已更新", "success"); }
      else { toast(errText(r), "error"); }
    }).catch(function () {
      setBusy(false); input.value = "";
      toast("头像上传失败", "error");
    });
  });
  $("lpAvatarReset").addEventListener("click", function () {
    confirmDialog("恢复默认头像", "确定恢复为默认头像吗？").then(function (ok) {
      if (!ok) { return; }
      api("/loginpage/avatar/delete", {}).then(function (r) {
        if (r && r.result === "success") { loginCfg.has_avatar = false; setAvatar(false, true); toast("已恢复默认头像", "success"); }
        else { toast(errText(r), "error"); }
      }).catch(function (e) { if (!e.authLost) { toast("恢复默认头像失败", "error"); } });
    });
  });
  $("lpBgPick").addEventListener("click", function () { $("lpBgFile").click(); });
  $("lpBgFile").addEventListener("change", function () {
    var f = this.files && this.files[0];
    var input = this;
    if (!f) { return; }
    if (!isImageFile(f)) { toast("仅支持图片文件", "warn"); input.value = ""; return; }
    setBusy(true, "正在压缩背景...");
    compressImage(f, 1280, 300 * 1024).then(function (blob) {
      setBusy(true, "正在上传背景...");
      return fetch("/loginpage/bg", {
        method: "POST",
        headers: { "Content-Type": "image/jpeg" },
        body: blob
      });
    }).then(function (res) { return res.json(); }).then(function (r) {
      setBusy(false); input.value = "";
      if (r && r.result === "success") { loginCfg.has_bg = true; setLoginBg(true, true); toast("登录页背景已更新", "success"); }
      else { toast(errText(r), "error"); }
    }).catch(function () {
      setBusy(false); input.value = "";
      toast("背景上传失败", "error");
    });
  });
  $("lpBgReset").addEventListener("click", function () {
    confirmDialog("恢复默认背景", "确定恢复为默认渐变背景吗？").then(function (ok) {
      if (!ok) { return; }
      api("/loginpage/bg/delete", {}).then(function (r) {
        if (r && r.result === "success") { loginCfg.has_bg = false; setLoginBg(false, true); toast("已恢复默认背景", "success"); }
        else { toast(errText(r), "error"); }
      }).catch(function (e) { if (!e.authLost) { toast("恢复默认背景失败", "error"); } });
    });
  });
  $("lpSave").addEventListener("click", function () {
    var user = ($("lpUser").value || "").replace(/^\s+|\s+$/g, "");
    var mate = ($("lpMate").value || "").replace(/^\s+|\s+$/g, "");
    var theme = normHex($("lpColorHex").value);
    var lines = ($("lpHint").value || "").replace(/\r/g, "").split("\n");
    if (lines.length > 2) { toast("登录提示最多两行", "warn"); return; }
    var h1 = (lines[0] || "").replace(/^\s+|\s+$/g, "");
    var h2 = (lines[1] || "").replace(/^\s+|\s+$/g, "");
    if (!user) { toast("请输入用户称呼", "warn"); return; }
    if (!mate) { toast("请输入角色称呼", "warn"); return; }
    if (!h1) { toast("请输入登录提示", "warn"); return; }
    if (!theme) { toast("主题色格式错误（#RRGGBB）", "warn"); return; }
    var btn = $("lpSave");
    btn.disabled = true;
    api("/loginpage/set", { user: user, mate: mate, hint1: h1, hint2: h2, theme: theme, stripes: $("lpStripes").checked ? "1" : "0" }).then(function (r) {
      btn.disabled = false;
      if (r && r.result === "success") { toast("登录页设置已保存", "success"); loadLoginCfg(); }
      else { toast(errText(r), "error"); }
    }).catch(function (e) {
      btn.disabled = false;
      if (!e.authLost) { toast("保存失败", "error"); }
    });
  });
  $("lpReset").addEventListener("click", function () {
    confirmDialog("恢复默认设置", "将恢复默认主题色、欢迎语、登录提示、背景纹理、头像与登录页背景，确定继续？").then(function (ok) {
      if (!ok) { return; }
      api("/loginpage/reset", {}).then(function (r) {
        if (r && r.result === "success") { toast("已恢复默认设置", "success"); loadLoginCfg(); }
        else { toast(errText(r), "error"); }
      }).catch(function (e) { if (!e.authLost) { toast("恢复默认设置失败", "error"); } });
    });
  });

  /* ---------- remote control (szxf -o szxf / REMO DM / QRZL -o qrzl) ---------- */
  function remoteErrText(r) {
    var code = r && r.error ? String(r.error) : "";
    if (code === "invalid_server_name") { return "请输入服务器域名"; }
    if (code === "invalid_uri") { return "请输入服务器地址"; }
    if (code === "invalid_port") { return "端口必须为 1-65535 的数字"; }
    if (code === "invalid_username") { return "请输入用户名"; }
    if (code === "invalid_password") { return "请输入密码"; }
    if (code === "invalid_report_time") { return "上报间隔必须为 10-29999999 之间的数字"; }
    if (code === "invalid_table") { return "上报表必须为 1-45 的逗号分隔数字，最长 127 字符"; }
    if (code === "invalid_whitelist") { return "白名单必须为空或以分号分隔的 MAC 地址（如 AA-BB-CC-DD-EE-FF）"; }
    if (code === "invalid_protocol_type" || code === "invalid_http_request_type" || code === "invalid_mqtt_type") { return "选项值无效"; }
    if (code === "invalid_http_path" || code === "invalid_http_cs_result_path" || code === "invalid_mqtt_server" ||
        code === "invalid_mqtt_username" || code === "invalid_mqtt_password" || code === "invalid_vsim_ip" || code === "invalid_ota_url") {
      return "输入内容无效（不能包含空格且不超过长度限制）";
    }
    if (code === "invalid_request_interval") { return "请求间隔必须为数字"; }
    if (code === "invalid_switch") { return "开关值无效"; }
    if (code === "invalid_speed") { return "限速必须为数字"; }
    if (code === "invalid_server_host") { return "服务器域名仅支持字母、数字、点、横线与下划线，最长 63 字符"; }
    if (code === "invalid_server_path") { return "接口路径必须以 / 开头，不能包含空格，最长 63 字符"; }
    if (code === "not_supported") { return "当前设备不支持远控配置"; }
    return "操作失败";
  }
  function qrzlShowRow(id, on) {
    var el = $(id);
    if (el) { el.style.display = on ? "" : "none"; }
  }
  function qrzlFillSelect(id, list, cur) {
    var el = $(id);
    if (!el) { return; }
    while (el.firstChild) { el.removeChild(el.firstChild); }
    var has = false, i;
    for (i = 0; i < list.length; i++) {
      var op = document.createElement("option");
      op.value = list[i].v;
      op.textContent = list[i].t;
      el.appendChild(op);
      if (list[i].v === cur) { has = true; }
    }
    if (!has) {
      var o2 = document.createElement("option");
      o2.value = cur;
      o2.textContent = cur ? cur : "未设置";
      el.insertBefore(o2, el.firstChild);
    }
    el.value = cur;
  }
  function qrzlProtoOptions(c) {
    var vals = ["MQTT", "HTTP", "XUNYOU_MQTT", "XLX", "HMM_MQTT", "QC_HTTP_POST", "CS_HTTP"];
    var out = [{ v: "NONE", t: "禁用（NONE）" }];
    for (var i = 0; i < vals.length; i++) { out.push({ v: vals[i], t: vals[i] }); }
    return out;
  }
  function qrzlEnumOptions(vals) {
    var out = [{ v: "", t: "未设置" }];
    for (var i = 0; i < vals.length; i++) { out.push({ v: vals[i], t: vals[i] }); }
    return out;
  }
  function qrzlSwOptions() {
    return [{ v: "0", t: "关闭" }, { v: "1", t: "开启" }];
  }
  function qrzlSwCur(v) {
    if (v === "0" || v === "1") { return v; }
    return v ? v : "0";
  }
  function renderQrzl(r, on) {
    var box = $("qrzlBox");
    if (box) { box.style.display = on ? "" : "none"; }
    if (!on) { return; }
    var c = r.caps || {}, g = r.cfg || {};
    qrzlFillSelect("qrProto", qrzlProtoOptions(c), g.protocol_type || "");
    qrzlFillSelect("qrHttpType", qrzlEnumOptions(["QICHENG", "XUNJI", "MY", "LD", "JIULING", "XINPU", "XUNYOU"]), g.http_request_type || "");
    $("qrHttpPath").value = g.http_path || "";
    $("qrInterval").value = g.request_interval || "";
    $("qrHttpCs").value = g.http_cs_result_path || "";
    qrzlFillSelect("qrMqttType", qrzlEnumOptions(["MQTT_TYPE_1", "KY", "XUNYOU"]), g.mqtt_type || "");
    $("qrMqttServer").value = g.mqtt_server || "";
    $("qrMqttUser").value = g.mqtt_username || "";
    $("qrMqttPass").value = g.mqtt_password || "";
    $("qrVsimIp").value = g.vsim_cloud_ip || "";
    $("qrVsimPort").value = g.vsim_cloud_port || "";
    qrzlFillSelect("qrAuth", qrzlSwOptions(), qrzlSwCur(g.authentic_switch));
    qrzlFillSelect("qrDisconn", qrzlSwOptions(), qrzlSwCur(g.user_net_disconnect));
    qrzlFillSelect("qrBand", qrzlSwOptions(), qrzlSwCur(g.lte_band_auto_switch));
    $("qrLimitDown").value = g.limit_down_speed || "";
    $("qrLimitUp").value = g.limit_up_speed || "";
    $("qrOtaUrl").value = g.ota_check_url || "";
    qrzlShowRow("qrRowProto", !!c.proto);
    qrzlShowRow("qrRowHttpType", !!c.http_type);
    qrzlShowRow("qrRowHttpPath", !!c.http_path);
    qrzlShowRow("qrRowInterval", !!c.http_interval);
    qrzlShowRow("qrRowHttpCs", !!c.http_cs);
    qrzlShowRow("qrRowMqttType", !!c.mqtt_type);
    qrzlShowRow("qrRowMqttServer", !!c.mqtt_srv);
    qrzlShowRow("qrRowMqttUser", !!c.mqtt_srv);
    qrzlShowRow("qrRowMqttPass", !!c.mqtt_srv);
    qrzlShowRow("qrRowVsimIp", !!c.vsim);
    qrzlShowRow("qrRowVsimPort", !!c.vsim);
    qrzlShowRow("qrRowAuth", !!c.auth);
    qrzlShowRow("qrRowDisconn", !!c.disconn);
    qrzlShowRow("qrRowBand", !!c.band);
    qrzlShowRow("qrRowLimitDown", !!c.limit);
    qrzlShowRow("qrRowLimitUp", !!c.limit);
    qrzlShowRow("qrRowOtaUrl", !!c.ota_url);
  }
  function renderAlk(r, on) {
    var box = $("alkBox");
    if (box) { box.style.display = on ? "" : "none"; }
    if (!on) { return; }
    var c = r.caps || {}, g = r.cfg || {};
    var hard = r.variant === "hardcoded";
    $("alkHost").value = g.serverhost || "";
    $("alkPort").value = g.serverport || "";
    $("alkTport").value = g.servertport || "";
    qrzlShowRow("alkRowHost", !!c.serverhost);
    qrzlShowRow("alkRowPort", !!c.serverport);
    qrzlShowRow("alkRowTport", !!c.servertport);
    for (var i = 1; i <= 9; i++) {
      $("alkPath" + i).value = g["serverpath" + i] || "";
      qrzlShowRow("alkRowPath" + i, !!c["serverpath" + i]);
    }
    qrzlShowRow("alkRowHard", hard);
    if (hard) {
      var hu = r.hardcoded_url ? String(r.hardcoded_url) : "";
      $("alkHardUrl").textContent = hu ? hu : "未设置";
    }
  }
  function remoteMsg(text, ok) {
    var el = $("remoteMsg");
    if (!el) { return; }
    el.textContent = text || "";
    el.className = "msg" + (text ? (ok ? " ok" : " err") : "");
  }
  function stopRemotePoll() {
    if (state.remote.timer) { clearTimeout(state.remote.timer); state.remote.timer = null; }
  }
  function scheduleRemotePoll(st) {
    stopRemotePoll();
    if (st !== "starting" || state.tab !== "remote") { return; }
    state.remote.timer = setTimeout(function () {
      state.remote.timer = null;
      if (state.tab === "remote") { refreshRemote(false); }
    }, 1000);
  }
  function refreshRemote(showOk) {
    return api("/remote/status").then(function (r) {
      if (!r || r.result !== "success") { stopRemotePoll(); remoteMsg(remoteErrText(r), false); return; }
      var st = r.state || "stopped";
      var remo = r.mode === "remo";
      var qrzl = r.mode === "qrzl";
      var alk = r.mode === "alk";
      state.remoteMode = r.mode ? String(r.mode) : "";
      state.remoteCaps = (qrzl || alk) ? (r.caps || {}) : null;
      var elName = $("remoteName"), elUri = $("remoteUri"), elPort = $("remotePort");
      $("remoteEnabled").value = r.enabled ? "1" : "0";
      elName.value = r.server_name || "";
      elName.maxLength = remo ? 127 : 128;
      elUri.value = r.uri_field || "";
      elUri.maxLength = remo ? 127 : 160;
      elPort.value = r.server_port || "";
      var elUriLabel = $("remoteUriLabel");
      if (elUriLabel) { elUriLabel.textContent = remo ? "服务器路径" : "服务器地址"; }
      var elDmTitle = $("remoteDmTitle");
      if (elDmTitle) { elDmTitle.textContent = remo ? "DM连接配置" : (qrzl ? "QRZL云控配置" : (alk ? "ALK云控配置" : "远控配置")); }
      var srvRows = $("remoteSrvRows");
      if (srvRows) { srvRows.style.display = (qrzl || alk) ? "none" : ""; }
      renderQrzl(r, qrzl);
      renderAlk(r, alk);
      var elProg = $("remoteProgram"), elState = $("remoteState"), elPs = $("remotePs"), elLog = $("remoteLog");
      var gen = r.gen ? String(r.gen).toLowerCase() : "";
      var genLabel = gen === "a" ? "早期 REMO-A" : (gen === "b" ? "中期 REMO-B" : (gen === "c" ? "晚期 REMO-C" : ""));
      if (qrzl) {
        if (r.available) {
          var qv = r.variant === "vsim" ? "qrzl_vsim（云卡）" : "qrzl_app（普通）";
          elProg.textContent = "云控程序可用：" + qv + (r.client ? " " + r.client : "") + (r.version ? "（" + r.version + "）" : "");
          elProg.style.color = "#3f6b32";
        } else {
          elProg.textContent = "未找到 QRZL 云控程序（qrzl_app / qrzl_vsim）";
          elProg.style.color = "#9b3d2e";
        }
      } else if (alk) {
        if (r.available) {
          var av = r.variant === "hardcoded" ? "iccid_check（硬编码）" : "iccid_check（NV 配置）";
          elProg.textContent = "云控程序可用：" + av + (r.client ? " " + r.client : "");
          elProg.style.color = "#3f6b32";
        } else {
          elProg.textContent = "未找到 ALK 云控程序（iccid_check）";
          elProg.style.color = "#9b3d2e";
        }
      } else if (r.available) {
        elProg.textContent = remo ? ("DM 服务可用" + (genLabel ? "（" + genLabel + "）" : "")) : "远控程序可用，当前远控受到支持";
        elProg.style.color = "#3f6b32";
      } else {
        elProg.textContent = remo ? "未找到 DM 服务程序，当前固件不支持 DM" : "远控文件不存在";
        elProg.style.color = "#9b3d2e";
      }
      if (st === "running") {
        elState.textContent = "运行中|PID " + (r.pid || 0);
        elState.style.color = "#9b3d2e";
      } else if (st === "starting") {
        elState.textContent = "启动中";
        elState.style.color = "#b06a1b";
      } else {
        elState.textContent = "未运行";
        elState.style.color = "#3f6b32";
      }
      if (r.ps) {
        elPs.textContent = r.ps;
        elPs.style.display = "block";
      } else {
        elPs.textContent = "";
        elPs.style.display = "none";
      }
      var elLogRow = $("remoteLogRow");
      if (st === "running" || st === "starting") {
        elLog.textContent = r.log ? r.log : "暂无输出";
        if (elLogRow) { elLogRow.style.display = ""; }
      } else {
        elLog.textContent = "";
        if (elLogRow) { elLogRow.style.display = "none"; }
      }
      var elNote = $("remoteNote");
      if (elNote) {
        elNote.textContent = qrzl
          ? "保存后写入 QRZL 云控程序（qrzl_app 普通 / qrzl_vsim 云卡）读取的 NV 并立即重启该程序；重启设备后仍按“是否启用”运行。\n\n• 是否启用：启用时启动 QRZL 云控程序；禁用时立即结束该程序，并在开机 15 秒后查杀原厂启动的进程（仅管控 qrzl_app / qrzl_vsim，不改动 jh_* 等其他组件）。\n• 字段为本机 QRZL 参数模板中的 qrzl_* NV 键与当前 qrzl_app/qrzl_vsim 二进制实际引用键的并集：云控协议（NONE / MQTT / HTTP / XUNYOU_MQTT / XLX / HMM_MQTT / QC_HTTP_POST / CS_HTTP）、上报类型（QICHENG / XUNJI / MY / LD / JIULING / XINPU / XUNYOU）、HTTP 地址 / 请求间隔 / CS 结果地址、MQTT 类型（MQTT_TYPE_1 / KY / XUNYOU）/ 服务器 / 用户名 / 密码、云卡平台服务器 / 端口、二次认证 / 断网 / 自动切频 / 限速 / OTA 检测地址。\n• 不同变种实现不同：MZ805 qrzl_app 只区分 空或 NONE（不启动业务云控线程）与其它值（启动新讯 MQTT 线程），不读取上报类型 / HTTP / MQTT 等键；DZ801/mz804-honyu 等 qrzl_app 按协议值选择 HTTP / MQTT / XLX / HMM_MQTT / QC_HTTP_POST / CS_HTTP 与上报类型；MZ804 qrzl_vsim 使用云卡平台服务器 / 端口。\n• 设备控制地址 devcontrol.szqrzl.com 固定写在程序中，无法通过 NV 修改；云控协议 NONE 仅关闭业务云控线程，设备控制线程仍会运行。\n\n注意：云控服务方可下发限速、断网、二次认证、OTA 升级或关机等指令，存在安全与隐私风险，请谨慎配置。"
          : (alk
          ? "保存后写入 ALK 云控程序（iccid_check）读取的 NV 并立即重启该程序；重启设备后仍按“是否启用”运行。\n\n• 是否启用：启用时启动 iccid_check；禁用时立即结束该程序，并在开机 5 秒后查杀原厂 /etc/rc 启动的进程（仅管控 iccid_check）。\n• NV 配置型（如 MZ803 v2.1）：读取 ro 分区键 alk_serverhost（服务器域名）、alk_serverport（HTTP 端口）、alk_servertport（模板保留 TCP 端口）、alk_serverpath1..9（接口路径；当前程序使用 1 配置获取 findConfig、2 设备状态 deviceState、3 设备信息上报 uploadDeviceInfo、4 流量上报 flowUpload）。保存时通过 NV 服务直接写入 ro 分区并提交。\n• 硬编码型（如 MZ803 V3.0-YT-135）：服务器地址与 Basic 认证信息写死在 iccid_check 中（上方显示从程序提取的固定地址），无法通过 NV 修改，仅支持启用 / 禁用。\n• 两种变种开机时都受 ro 键 factory_flag（不能为 0）与 test_flag（不能为 1）门控，本页不会修改这两个键。\n\n注意：ALK 云控服务方可下发 SIM 切卡、限速、WiFi 修改、强制重启 / 恢复出厂等指令（视变种而定），存在安全与隐私风险，请仅使用可信服务器。"
          : (remo
          ? "保存后写入设备配置并持久化，重启后生效。\n\n• 启用：设备按下方填写的服务器信息连接 DM 服务器。\n• 禁用：停止 DM 上报；晚期固件还会阻止其回退到内置服务器。\n• 服务器域名 / 路径 / 端口可留空，修改后请重启设备生效。\n\n注意：连接外部服务器存在安全与隐私风险，服务方可能下发限速指令、远程命令，甚至获取位置信息。请仅使用可信服务器。"
          : "保存后立即启动或停止远控程序，并写入设备配置；重启后仍按“是否启用”自动运行。\n\n• 启用：连接下方填写的远控服务器。\n• 禁用：立即停止远控程序。\n\n注意：连接外部服务器存在安全与隐私风险，服务方可能下发限速指令、远程命令，甚至获取位置信息（把随身 WiFi 变成定位器）。请仅使用可信服务器。"));
      }
      if (r.mode === "remo" && r.mqtt) {
        refreshMqtt(false);
      } else {
        var mq = $("mqttCard");
        if (mq) { mq.style.display = "none"; }
      }
      if (r.mode === "remo" && r.auth) {
        refreshAuth(false);
      } else {
        var ac = $("authCard");
        if (ac) { ac.style.display = "none"; }
      }
      if (showOk !== false) { remoteMsg("读取成功", true); }
      if (showOk) { toast("已刷新"); }
      scheduleRemotePoll(st);
    }).catch(function (e) { if (!e.authLost) { stopRemotePoll(); remoteMsg("操作失败", false); } });
  }
  function mqttMsg(text, ok) {
    var el = $("mqttMsg");
    if (!el) { return; }
    el.textContent = text || "";
    el.className = "msg" + (text ? (ok ? " ok" : " err") : "");
  }
  function renderMqtt(m) {
    var card = $("mqttCard");
    if (!card) { return; }
    if (!m || !m.available) { card.style.display = "none"; return; }
    card.style.display = "";
    $("mqttProgram").textContent = "MQTT 客户端可用" + (m.client ? "（" + m.client + "）" : "");
    $("mqttProgram").style.color = "#3f6b32";
    $("mqttEnabled").value = m.enabled ? "1" : "0";
    $("mqttHost").value = m.host || "";
    $("mqttPort").value = m.port || "";
    $("mqttUser").value = m.username || "";
    $("mqttPass").value = m.password || "";
    $("mqttReport").value = m.report_time || "";
    $("mqttTableFirst").value = m.table_first || "";
    $("mqttTableLoop").value = m.table_loop || "";
    var elState = $("mqttState"), elPs = $("mqttPs");
    if ((m.state || "stopped") === "running") {
      elState.textContent = "运行中|PID " + (m.pid || 0);
      elState.style.color = "#9b3d2e";
    } else {
      elState.textContent = "未运行";
      elState.style.color = "#3f6b32";
    }
    if (m.ps) {
      elPs.textContent = m.ps;
      elPs.style.display = "block";
    } else {
      elPs.textContent = "";
      elPs.style.display = "none";
    }
    var mqttRow = $("mqttLogRow");
    if ((m.state || "stopped") === "running") {
      $("mqttLog").textContent = m.log ? m.log : "暂无输出";
      if (mqttRow) { mqttRow.style.display = ""; }
    } else {
      $("mqttLog").textContent = "";
      if (mqttRow) { mqttRow.style.display = "none"; }
    }
    var note = $("mqttNote");
    if (note) {
      note.textContent = "保存后写入设备配置，并立即重启 MQTT 客户端（重启设备后仍保留）。\n\n• 启用：客户端连接下方填写的 MQTT 服务器并定期上报。\n• 禁用：立即停止客户端，开机后也不会运行。\n• 上报间隔单位为秒；上报表为 1-45 的编号，用英文逗号分隔。\n\n注意：MQTT 服务器可下发限速、短信、VPN、白名单、重启/关机、恢复出厂等远程指令，存在安全与隐私风险，请仅使用可信服务器。";
    }
  }
  function refreshMqtt(showOk) {
    if (!$("mqttCard")) { return; }
    if (showOk !== false) { mqttMsg("正在读取...", true); }
    return api("/remote/mqtt/status").then(function (m) {
      if (m && m.result === "success") {
        if (m.available) {
          renderMqtt(m);
          if (showOk !== false) { mqttMsg("读取成功", true); }
        } else {
          var card = $("mqttCard");
          if (card) { card.style.display = "none"; }
          if (showOk !== false) { mqttMsg(remoteErrText({ error: "not_supported" }), false); }
        }
      } else { mqttMsg(remoteErrText(m), false); }
      if (showOk) { toast("已刷新"); }
    }).catch(function (e) { if (!e.authLost) { mqttMsg("操作失败", false); } });
  }
  function validMqttTable(v) {
    if (!v || v.length > 127) { return false; }
    var parts = v.split(",");
    for (var i = 0; i < parts.length; i++) {
      if (!/^[0-9]{1,2}$/.test(parts[i])) { return false; }
      var n = parseInt(parts[i], 10);
      if (n < 1 || n > 45) { return false; }
    }
    return true;
  }
  function saveMqtt() {
    var enabled = $("mqttEnabled").value === "1" ? "1" : "0";
    var host = String($("mqttHost").value || "").replace(/^\s+|\s+$/g, "");
    var port = String($("mqttPort").value || "").replace(/^\s+|\s+$/g, "");
    var user = String($("mqttUser").value || "").replace(/^\s+|\s+$/g, "");
    var pass = String($("mqttPass").value || "").replace(/^\s+|\s+$/g, "");
    var report = String($("mqttReport").value || "").replace(/^\s+|\s+$/g, "");
    var tfirst = String($("mqttTableFirst").value || "").replace(/^\s+|\s+$/g, "");
    var tloop = String($("mqttTableLoop").value || "").replace(/^\s+|\s+$/g, "");
    if (!host || host.length > 63 || /\s/.test(host)) { mqttMsg("请输入服务器域名", false); return; }
    if (!/^[0-9]{1,5}$/.test(port) || parseInt(port, 10) < 1 || parseInt(port, 10) > 65535) { mqttMsg("端口必须为 1-65535 的数字", false); return; }
    if (!user || user.length > 63 || /\s/.test(user)) { mqttMsg("请输入用户名", false); return; }
    if (!pass || pass.length > 255 || /\s/.test(pass)) { mqttMsg("请输入密码", false); return; }
    if (!/^[0-9]{1,8}$/.test(report) || parseInt(report, 10) < 10 || parseInt(report, 10) > 29999999) { mqttMsg("上报间隔必须为 10-29999999 之间的数字", false); return; }
    if (!validMqttTable(tfirst) || !validMqttTable(tloop)) { mqttMsg("上报表必须为 1-45 的逗号分隔数字，最长 127 字符", false); return; }
    mqttMsg("正在保存...", true);
    api("/remote/mqtt/set", {
      enabled: enabled, server_name: host, server_port: port,
      username: user, password: pass, report_time: report,
      table_first: tfirst, table_loop: tloop
    }).then(function (r) {
      if (r && r.result === "success") {
        mqttMsg("保存成功", true);
        refreshMqtt(false);
      } else { mqttMsg(remoteErrText(r), false); }
    }).catch(function (e) { if (!e.authLost) { mqttMsg("操作失败", false); } });
  }
  function saveQrzl(enabled) {
    var c = state.remoteCaps || {};
    var data = { enabled: enabled };
    function qval(id) {
      var el = $(id);
      return el ? String(el.value || "").replace(/^\s+|\s+$/g, "") : "";
    }
    var iv = qval("qrInterval"), vp = qval("qrVsimPort"), ld = qval("qrLimitDown"), lu = qval("qrLimitUp");
    if (c.http_interval && iv && !/^[0-9]{1,9}$/.test(iv)) { remoteMsg("请求间隔必须为数字", false); return; }
    if (c.vsim && vp && (!/^[0-9]{1,5}$/.test(vp) || parseInt(vp, 10) < 1 || parseInt(vp, 10) > 65535)) { remoteMsg("端口必须为 1-65535 的数字", false); return; }
    if (c.limit && ((ld && !/^[0-9]{1,9}$/.test(ld)) || (lu && !/^[0-9]{1,9}$/.test(lu)))) { remoteMsg("限速必须为数字", false); return; }
    function add(key, cap, id) {
      if (!cap) { return; }
      data[key] = qval(id);
    }
    add("protocol_type", c.proto, "qrProto");
    add("http_request_type", c.http_type, "qrHttpType");
    add("http_path", c.http_path, "qrHttpPath");
    add("request_interval", c.http_interval, "qrInterval");
    add("http_cs_result_path", c.http_cs, "qrHttpCs");
    add("mqtt_type", c.mqtt_type, "qrMqttType");
    add("mqtt_server", c.mqtt_srv, "qrMqttServer");
    add("mqtt_username", c.mqtt_srv, "qrMqttUser");
    add("mqtt_password", c.mqtt_srv, "qrMqttPass");
    add("vsim_cloud_ip", c.vsim, "qrVsimIp");
    add("vsim_cloud_port", c.vsim, "qrVsimPort");
    add("authentic_switch", c.auth, "qrAuth");
    add("user_net_disconnect", c.disconn, "qrDisconn");
    add("lte_band_auto_switch", c.band, "qrBand");
    add("limit_down_speed", c.limit, "qrLimitDown");
    add("limit_up_speed", c.limit, "qrLimitUp");
    add("ota_check_url", c.ota_url, "qrOtaUrl");
    remoteMsg("正在保存...", true);
    api("/remote/set", data).then(function (r) {
      if (r && r.result === "success") {
        remoteMsg("保存成功", true);
        refreshRemote(false);
      } else { remoteMsg(remoteErrText(r), false); }
    }).catch(function (e) { if (!e.authLost) { remoteMsg("操作失败", false); } });
  }
  function saveAlk(enabled) {
    var c = state.remoteCaps || {};
    var data = { enabled: enabled };
    function aval(id) {
      var el = $(id);
      return el ? String(el.value || "").replace(/^\s+|\s+$/g, "") : "";
    }
    function badPort(v) { return !!v && (!/^[0-9]{1,5}$/.test(v) || parseInt(v, 10) < 1 || parseInt(v, 10) > 65535); }
    var host = aval("alkHost");
    if (c.serverhost && host && !/^[A-Za-z0-9._-]{1,63}$/.test(host)) { remoteMsg("服务器域名仅支持字母、数字、点、横线与下划线，最长 63 字符", false); return; }
    if (c.serverport && badPort(aval("alkPort"))) { remoteMsg("端口必须为 1-65535 的数字", false); return; }
    if (c.servertport && badPort(aval("alkTport"))) { remoteMsg("端口必须为 1-65535 的数字", false); return; }
    if (c.serverhost) { data.serverhost = host; }
    if (c.serverport) { data.serverport = aval("alkPort"); }
    if (c.servertport) { data.servertport = aval("alkTport"); }
    for (var i = 1; i <= 9; i++) {
      if (!c["serverpath" + i]) { continue; }
      var pv = aval("alkPath" + i);
      if (pv && (pv.length > 63 || /\s/.test(pv) || pv.charAt(0) !== "/")) { remoteMsg("接口路径必须以 / 开头，不能包含空格，最长 63 字符", false); return; }
      data["serverpath" + i] = pv;
    }
    remoteMsg("正在保存...", true);
    api("/remote/set", data).then(function (r) {
      if (r && r.result === "success") {
        remoteMsg("保存成功", true);
        refreshRemote(false);
      } else { remoteMsg(remoteErrText(r), false); }
    }).catch(function (e) { if (!e.authLost) { remoteMsg("操作失败", false); } });
  }
  function saveRemote() {
    var enabled = $("remoteEnabled").value === "1" ? "1" : "0";
    if (state.remoteMode === "qrzl") { saveQrzl(enabled); return; }
    if (state.remoteMode === "alk") { saveAlk(enabled); return; }
    var name = String($("remoteName").value || "").replace(/^\s+|\s+$/g, "");
    var uri = String($("remoteUri").value || "").replace(/^\s+|\s+$/g, "");
    var port = String($("remotePort").value || "").replace(/^\s+|\s+$/g, "");
    if (!name && state.remoteMode !== "remo") { remoteMsg("请输入服务器域名", false); return; }
    if (!uri && state.remoteMode !== "remo") { remoteMsg("请输入服务器地址", false); return; }
    if (port) {
      if (!/^[0-9]{1,5}$/.test(port) || parseInt(port, 10) < 1 || parseInt(port, 10) > 65535) { remoteMsg("端口必须为 1-65535 的数字", false); return; }
    } else if (state.remoteMode !== "remo") {
      remoteMsg("端口必须为 1-65535 的数字", false); return;
    }
    remoteMsg("正在保存...", true);
    api("/remote/set", { enabled: enabled, server_name: name, uri_field: uri, server_port: port }).then(function (r) {
      if (r && r.result === "success") {
        remoteMsg("保存成功", true);
        refreshRemote(false);
      } else { remoteMsg(remoteErrText(r), false); }
    }).catch(function (e) { if (!e.authLost) { remoteMsg("操作失败", false); } });
  }
  function authMsg(text, ok) {
    var el = $("authMsg");
    if (!el) { return; }
    el.textContent = text || "";
    el.className = "msg" + (text ? (ok ? " ok" : " err") : "");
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
    var card = $("authCard");
    if (!card) { return; }
    if (!m || !m.available) { card.style.display = "none"; return; }
    card.style.display = "";
    $("authProgram").textContent = "二次认证客户端可用" + (m.client ? "（" + m.client + "）" : "");
    $("authProgram").style.color = "#3f6b32";
    $("authEnabled").value = m.enabled ? "1" : "0";
    $("authHost").value = m.host || "";
    $("authPath").value = m.path || "";
    $("authWhitelist").value = m.whitelist || "";
    $("authWhitelistKey").textContent = m.whitelist_key ? ("NV: " + m.whitelist_key + (m.slot ? "（remo_uicc_sim=" + m.slot + "）" : "")) : "";
    var elState = $("authState"), elPs = $("authPs");
    if ((m.state || "stopped") === "running") {
      elState.textContent = "运行中|PID " + (m.pid || 0);
      elState.style.color = "#9b3d2e";
    } else {
      elState.textContent = "未运行";
      elState.style.color = "#3f6b32";
    }
    if (m.ps) {
      elPs.textContent = m.ps;
      elPs.style.display = "block";
    } else {
      elPs.textContent = "";
      elPs.style.display = "none";
    }
    var elEnf = $("authEnforce");
    if (m.local_switch === "1") {
      elEnf.textContent = "已开启（白名单外的终端会被拦截）";
      elEnf.style.color = "#9b3d2e";
    } else {
      elEnf.textContent = "未开启（终端可正常上网）";
      elEnf.style.color = "#3f6b32";
    }
    var authRow = $("authLogRow");
    if ((m.state || "stopped") === "running") {
      $("authLog").textContent = m.log ? m.log : "暂无输出";
      if (authRow) { authRow.style.display = ""; }
    } else {
      $("authLog").textContent = "";
      if (authRow) { authRow.style.display = "none"; }
    }
    var note = $("authNote");
    if (note) {
      note.textContent = "保存后写入设备配置，并立即重启二次认证程序（重启设备后仍保留）。\n\n• 启用：未认证的终端需在认证页面完成短信认证后才能上网。\n• 禁用：立即停止认证程序，所有终端可正常上网。\n• 认证服务器地址为 http://服务器/路径；白名单填写可直接上网的 MAC 地址，多个地址用分号分隔（如 AA-BB-CC-DD-EE-FF）。\n\n注意：二次认证会连接外部服务器，并可能拦截未认证终端的网络访问，请谨慎配置。";
    }
  }
  function refreshAuth(showOk) {
    if (!$("authCard")) { return; }
    if (showOk !== false) { authMsg("正在读取...", true); }
    return api("/remote/auth/status").then(function (m) {
      if (m && m.result === "success") {
        if (m.available) {
          renderAuth(m);
          if (showOk !== false) { authMsg("读取成功", true); }
        } else {
          var card = $("authCard");
          if (card) { card.style.display = "none"; }
          if (showOk !== false) { authMsg(remoteErrText({ error: "not_supported" }), false); }
        }
      } else { authMsg(remoteErrText(m), false); }
      if (showOk) { toast("已刷新"); }
    }).catch(function (e) { if (!e.authLost) { authMsg("操作失败", false); } });
  }
  function saveAuth() {
    var enabled = $("authEnabled").value === "1" ? "1" : "0";
    var host = String($("authHost").value || "").replace(/^\s+|\s+$/g, "");
    var path = String($("authPath").value || "").replace(/^\s+|\s+$/g, "");
    var whitelist = String($("authWhitelist").value || "").replace(/^\s+|\s+$/g, "");
    if (!host || host.length > 127 || /\s/.test(host) || host.indexOf("/") >= 0) { authMsg("请输入服务器域名", false); return; }
    if (!path || path.length > 127 || /\s/.test(path) || path.charAt(0) !== "/") { authMsg("请输入服务器地址", false); return; }
    if (!validAuthWhitelist(whitelist)) { authMsg("白名单必须为空或以分号分隔的 MAC 地址（如 AA-BB-CC-DD-EE-FF）", false); return; }
    authMsg("正在保存...", true);
    api("/remote/auth/set", { enabled: enabled, server_name: host, uri_field: path, whitelist: whitelist }).then(function (r) {
      if (r && r.result === "success") {
        authMsg("保存成功", true);
        refreshAuth(false);
      } else { authMsg(remoteErrText(r), false); }
    }).catch(function (e) { if (!e.authLost) { authMsg("操作失败", false); } });
  }
  /* ---------- upgrade control (REMO FOTA service, -o remo) ---------- */
  function fotaErrText(r) {
    var code = r && r.error ? String(r.error) : "";
    if (code === "invalid_auto_update") { return "自动检测设置无效"; }
    if (code === "invalid_interval_day") { return "自动检测周期必须为 1-365 的数字"; }
    if (code === "invalid_allow_roaming") { return "漫游升级设置无效"; }
    if (code === "not_supported") { return "当前设备不支持升级控制"; }
    return remoteErrText(r);
  }
  function fotaMsg(text, ok) {
    var el = $("fotaMsg");
    if (!el) { return; }
    el.textContent = text || "";
    el.className = "msg" + (text ? (ok ? " ok" : " err") : "");
  }
  function renderFota(f) {
    if (!f || !f.available) {
      var prog = $("fotaProgram");
      if (prog) { prog.textContent = "未找到升级服务程序"; prog.style.color = "#9b3d2e"; }
      return;
    }
    $("fotaProgram").textContent = "升级服务可用" + (f.client ? "（" + f.client + "）" : "");
    $("fotaProgram").style.color = "#3f6b32";
    $("fotaHost").value = f.host || "";
    $("fotaPort").value = f.port || "";
    $("fotaAuto").value = f.auto_update === "0" ? "0" : "1";
    $("fotaInterval").value = f.interval_day || "15";
    $("fotaRoaming").value = f.allow_roaming === "1" ? "1" : "0";
    $("fotaVersion").textContent = f.version || "-";
    var elState = $("fotaState"), elPs = $("fotaPs");
    if ((f.state || "stopped") === "running") {
      elState.textContent = "运行中|PID " + (f.pid || 0);
      elState.style.color = "#9b3d2e";
    } else {
      elState.textContent = "未运行";
      elState.style.color = "#3f6b32";
    }
    if (f.ps) {
      elPs.textContent = f.ps;
      elPs.style.display = "block";
    } else {
      elPs.textContent = "";
      elPs.style.display = "none";
    }
    var fotaRow = $("fotaLogRow");
    if ((f.state || "stopped") === "running") {
      $("fotaLog").textContent = f.log ? f.log : "暂无输出";
      if (fotaRow) { fotaRow.style.display = ""; }
    } else {
      $("fotaLog").textContent = "";
      if (fotaRow) { fotaRow.style.display = "none"; }
    }
    var note = $("fotaNote");
    if (note) {
      note.textContent = "保存后写入设备配置；修改升级服务器或端口后需重启设备生效。\n• 自动检测：开启后设备定时检测新版本，关闭后不再自动检测；周期单位为天。\n• 允许漫游时升级：开启后漫游状态下也会检测和下载，可能产生漫游费用。\n\n注意：升级服务会连接服务器并下载安装程序，请仅使用可信服务器。";
    }
  }
  function refreshFota(showOk) {
    if (!$("panel-fota")) { return Promise.resolve(); }
    if (showOk !== false) { fotaMsg("正在读取...", true); }
    return api("/fota/status").then(function (f) {
      if (f && f.result === "success") {
        if (f.available) {
          renderFota(f);
          if (showOk !== false) { fotaMsg("读取成功", true); }
        } else {
          renderFota(f);
          if (showOk !== false) { fotaMsg(fotaErrText({ error: "not_supported" }), false); }
        }
      } else { fotaMsg(fotaErrText(f), false); }
      if (showOk) { toast("已刷新"); }
    }).catch(function (e) { if (!e.authLost) { fotaMsg("操作失败", false); } });
  }
  function saveFota() {
    var host = String($("fotaHost").value || "").replace(/^\s+|\s+$/g, "");
    var port = String($("fotaPort").value || "").replace(/^\s+|\s+$/g, "");
    var auto = $("fotaAuto").value === "0" ? "0" : "1";
    var interval = String($("fotaInterval").value || "").replace(/^\s+|\s+$/g, "");
    var roaming = $("fotaRoaming").value === "1" ? "1" : "0";
    if (!host || host.length > 127 || /\s/.test(host) || host.indexOf("/") >= 0) { fotaMsg("请输入服务器域名", false); return; }
    if (!/^[0-9]{1,5}$/.test(port) || parseInt(port, 10) < 1 || parseInt(port, 10) > 65535) { fotaMsg("端口必须为 1-65535 的数字", false); return; }
    if (!/^[0-9]{1,3}$/.test(interval) || parseInt(interval, 10) < 1 || parseInt(interval, 10) > 365) { fotaMsg("自动检测周期必须为 1-365 的数字", false); return; }
    fotaMsg("正在保存...", true);
    api("/fota/set", { server_name: host, server_port: port, auto_update: auto, interval_day: interval, allow_roaming: roaming }).then(function (r) {
      if (r && r.result === "success") {
        fotaMsg("保存成功，修改升级服务器或端口后需重启设备生效", true);
        refreshFota(false);
      } else { fotaMsg(fotaErrText(r), false); }
    }).catch(function (e) { if (!e.authLost) { fotaMsg("操作失败", false); } });
  }

  function probeCapability() {
    return fetch("/optimize/status", { cache: "no-store" }).then(function (res) { return res.json(); }).then(function (r) {
      var mode = (r && r.remote) ? String(r.remote) : ((r && (r.profile === "szxf" || r.profile === "remo")) ? String(r.profile) : "");
      state.remoteAvailable = (mode === "szxf" || mode === "remo" || mode === "qrzl" || mode === "alk");
      state.remoteMode = state.remoteAvailable ? mode : "";
      var tab = $("tabRemote");
      if (tab) { tab.style.display = state.remoteAvailable ? "" : "none"; }
      if (!state.remoteAvailable && state.tab === "remote") { switchTab("baseband"); }
      var ft = $("tabFota");
      if (mode === "remo" && r && typeof r.fota !== "undefined") {
        var fotaOk = r.fota === true;
        state.fotaAvailable = fotaOk;
        if (ft) { ft.style.display = fotaOk ? "" : "none"; }
        if (!fotaOk && state.tab === "fota") { switchTab("baseband"); }
        return null;
      }
      if (mode === "remo") {
        return fetch("/fota/status", { cache: "no-store" }).then(function (res2) { return res2.json(); }).then(function (fr) {
          var ok = !!(fr && fr.result === "success" && fr.available);
          state.fotaAvailable = ok;
          if (ft) { ft.style.display = ok ? "" : "none"; }
          if (!ok && state.tab === "fota") { switchTab("baseband"); }
        }).catch(function () {
          state.fotaAvailable = false;
          if (ft) { ft.style.display = "none"; }
          if (state.tab === "fota") { switchTab("baseband"); }
        });
      }
      state.fotaAvailable = false;
      if (ft) { ft.style.display = "none"; }
      if (state.tab === "fota") { switchTab("baseband"); }
    }).catch(function () {});
  }
  $("btnRemoteRefresh").addEventListener("click", function () { refreshRemote(true); });
  $("btnRemoteSave").addEventListener("click", saveRemote);
  if ($("btnMqttRefresh")) { $("btnMqttRefresh").addEventListener("click", function () { refreshMqtt(true); }); }
  if ($("btnMqttSave")) { $("btnMqttSave").addEventListener("click", saveMqtt); }
  if ($("btnAuthRefresh")) { $("btnAuthRefresh").addEventListener("click", function () { refreshAuth(true); }); }
  if ($("btnAuthSave")) { $("btnAuthSave").addEventListener("click", saveAuth); }
  if ($("btnFotaRefresh")) { $("btnFotaRefresh").addEventListener("click", function () { refreshFota(true); }); }
  if ($("btnFotaSave")) { $("btnFotaSave").addEventListener("click", saveFota); }

  /* Collapse all help notes by default; click the "?" bar to expand. */
  function setupHelpCollapse() {
    var notes = document.querySelectorAll(".form-note");
    for (var i = 0; i < notes.length; i++) {
      var note = notes[i];
      if (note.getAttribute("data-help-ready") === "1") { continue; }
      var body = document.createElement("div");
      body.className = "help-body";
      var kids = Array.prototype.slice.call(note.childNodes);
      for (var k = 0; k < kids.length; k++) {
        var n = kids[k];
        if (n.nodeType === 1 && n.className && n.className.indexOf("help-icon") >= 0) {
          if (n.parentNode === note) { note.removeChild(n); }
          continue;
        }
        body.appendChild(n);
      }
      var bar = document.createElement("div");
      bar.className = "help-bar";
      var ic = document.createElement("span");
      ic.className = "help-icon";
      ic.textContent = "?";
      bar.appendChild(ic);
      var lbl = document.createElement("span");
      lbl.className = "help-label";
      lbl.textContent = "查看帮助";
      bar.appendChild(lbl);
      note.appendChild(bar);
      note.appendChild(body);
      note.setAttribute("data-help-ready", "1");
      (function (nt, textEl) {
        nt.querySelector(".help-bar").addEventListener("click", function () {
          nt.classList.toggle("open");
          textEl.textContent = nt.classList.contains("open") ? "收起帮助" : "查看帮助";
        });
      })(note, lbl);
    }
  }

  /* ---------- init ---------- */
  function init() {
    setupHelpCollapse();
    renderDebugQuick();
    updateNetLabel();
    applyLoginCfg(loginCfg);
    loadLoginCfg();
    probeCapability();
    fetch("/auth/status", { cache: "no-store" }).then(function (res) { return res.json(); }).then(function (r) {
      if (r && r.result === "success") {
        setMeta(r);
        if (r.login) { showApp(); } else { showLogin(""); applyLoginLock(r); }
      } else {
        showLogin("");
      }
    }).catch(function () {
      showLogin("无法连接设备 :39 端口");
    });
  }

  init();
})();
