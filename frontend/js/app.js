(function () {
  "use strict";

  var $ = function (id) { return document.getElementById(id); };
  var loginView = $("loginView");
  var appView = $("appView");
  var meta = { version: "1.0.0", project: "https://github.com/punguin-32k/zx297520_39_web", banner: "zx297520_39_webd By punguin-32k" };

  var state = {
    tab: "baseband",
    baseband: { sn: "", imei: "", wifi_mac: "", lan_mac: "" },
    band: { support: "", locked: "", reside: "" },
    cell: { status: null, neighborsTimer: null, neighborsTries: 0, neighborsRunning: false, neighborsCells: [] },
    nic: { cur: null, curMode: "1", curFuncs: "", curNet: "rndis", curNetNv: "select_rndis" },
    debug: { type: "at" }
  };

  var MODE_NAMES = { "0": "用户模式", "1": "调试模式", "2": "仅 AT 模式（工厂）", "3": "AMT 模式" };
  var MODE_DEFAULT_FUNCS = { "0": ["rndis"], "1": ["rndis", "diag", "adb", "serial"], "2": ["serial", "diag"], "3": ["serial", "diag"] };
  var NET_NAMES = { rndis: "RNDIS", ecm: "ECM", mbim: "MBIM" };
  var NET_NV = { rndis: "select_rndis", ecm: "select_rndis", mbim: "select_mbim" };
  var AT_QUICK = ["AT+CSQ", "AT+BOARDNUM?", "AT+CGEQOSRDP=1", "AT+ZCARDSWITCH?", "AT+ZMODE?", "AT+ZEMSCI?"];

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
  function confirmDialog(title, message) {
    return new Promise(function (resolve) {
      modalResolve = resolve;
      $("modalTitle").textContent = title || "确认";
      $("modalBody").textContent = message || "";
      $("modalMask").classList.remove("hidden");
    });
  }
  function closeModal(ok) {
    $("modalMask").classList.add("hidden");
    var r = modalResolve;
    modalResolve = null;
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

  function handleAuthLost() {
    stopNeighborPolling();
    appView.classList.add("hidden");
    loginView.classList.remove("hidden");
    $("loginError").textContent = "登录已过期，请重新登录";
    $("loginPassword").value = "";
    $("loginPassword").focus();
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
      invalid_sn: "SN 必须为 14 位数字", invalid_imei: "IMEI 必须为 15 位数字",
      invalid_wifi_mac: "Wi-Fi MAC 格式错误", invalid_lan_mac: "LAN MAC 格式错误",
      invalid_band_list: "频段列表无效", invalid_cell_lock: "频段或 PCI 参数无效",
      invalid_at_cmd: "AT 命令格式错误", invalid_cmd: "命令为空", cmd_too_long: "命令过长",
      invalid_mode: "模式参数无效", invalid_net: "网卡类型无效", invalid_funcs: "功能选择无效",
      write_failed: "写入失败", read_failed: "读取失败", exec_failed: "执行失败", not_found: "接口不存在",
      invalid_user: "用户称呼不能为空或过长（最多 16 字）", invalid_mate: "角色称呼不能为空或过长（最多 16 字）",
      invalid_hint: "登录提示无效（最多两行，每行不超过 160 字节）", invalid_theme: "主题色格式错误（#RRGGBB）",
      invalid_stripes: "背景纹理参数无效", avatar_too_large: "头像不能超过 200KB", invalid_image: "仅支持 PNG / JPG 图片",
      upload_failed: "头像上传失败"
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
    theme: "#39C5BB", stripes: true, has_avatar: false
  };
  var loginCfg = {
    user: DEFAULT_CFG.user, mate: DEFAULT_CFG.mate, hint1: DEFAULT_CFG.hint1, hint2: DEFAULT_CFG.hint2,
    theme: DEFAULT_CFG.theme, stripes: true, has_avatar: false
  };
  var avatarTs = 0;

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
    avatarTs = Date.now();
    setAvatar(!!cfg.has_avatar, false);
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
    var sp = $("sideProject"); if (sp) { sp.href = meta.project; }
    var fp = $("footProject"); if (fp) { fp.href = meta.project; }
  }

  function showLogin(msg) {
    stopNeighborPolling();
    appView.classList.add("hidden");
    loginView.classList.remove("hidden");
    $("loginError").textContent = msg || "";
    setTimeout(function () { $("loginPassword").focus(); }, 50);
  }

  function showApp() {
    loginView.classList.add("hidden");
    appView.classList.remove("hidden");
    switchTab(state.tab || "baseband", true);
    refreshBaseband();
    refreshBand();
    refreshCell();
    refreshNic();
  }

  $("loginForm").addEventListener("submit", function (e) {
    e.preventDefault();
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
    api("/auth/logout", {}).then(function () {
      stopNeighborPolling();
      showLogin("已退出登录");
    }).catch(function () {
      showLogin("");
    });
  });

  /* ---------- tabs ---------- */
  function switchTab(name, force) {
    if (!force && state.tab === name) { return; }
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
      pt.textContent = { baseband: "设备信息", band: "频段锁定", cell: "小区锁定", debug: "命令调试", nic: "网卡配置", loginpage: "登录页管理", about: "关于" }[name] || "";
    }
    if (name === "cell") { refreshCell(); }
    if (name === "nic") { refreshNic(); }
    if (name === "band") { refreshBand(); }
    if (name === "loginpage") { loadLoginCfg(); }
  }
  $("tabs").addEventListener("click", function (e) {
    var btn = e.target.closest ? e.target.closest(".tab") : null;
    if (btn) { switchTab(btn.getAttribute("data-tab")); }
  });
  $("btnRefreshAll").addEventListener("click", function () {
    if (state.tab === "baseband") { refreshBaseband(); }
    else if (state.tab === "band") { refreshBand(); }
    else if (state.tab === "cell") { refreshCell(); }
    else if (state.tab === "nic") { refreshNic(); }
    else if (state.tab === "debug") { toast("命令调试页无需刷新"); }
    else if (state.tab === "loginpage") { loadLoginCfg().then(function () { toast("已刷新"); }); }
    else { toast("当前页面无需刷新"); }
  });

  /* ---------- baseband ---------- */
  function refreshBaseband() {
    return api("/baseband/status").then(function (r) {
      if (!r || r.result !== "success") { toast(errText(r), "error"); return; }
      state.baseband = r;
      $("bbSn").textContent = r.sn || "--";
      $("bbImei").textContent = r.imei || "--";
      $("bbWifiMac").textContent = r.wifi_mac || "--";
      $("bbLanMac").textContent = r.lan_mac || "--";
      $("inSn").placeholder = "当前: " + (r.sn || "--");
      $("inImei").placeholder = "当前: " + (r.imei || "--");
      $("inWifiMac").placeholder = "当前: " + (r.wifi_mac || "--");
      $("inLanMac").placeholder = "当前: " + (r.lan_mac || "--");
    }).catch(function (e) { if (!e.authLost) { toast("获取设备信息失败", "error"); } });
  }
  $("bbRefresh").addEventListener("click", refreshBaseband);

  function normMac(v) {
    var s = String(v || "").replace(/[:-]/g, "").toUpperCase();
    if (!/^[0-9A-F]{12}$/.test(s)) { return null; }
    return s;
  }

  function doSetBaseband(path, key, value, label) {
    return confirmDialog("确认修改", "确定要修改 " + label + " 为 " + value + " 吗？").then(function (ok) {
      if (!ok) { return; }
      var data = {};
      data[key] = value;
      return api(path, data).then(function (r) {
        if (r && r.result === "success") { toast(label + " 修改成功", "success"); refreshBaseband(); }
        else { toast(errText(r), "error"); }
      }).catch(function (e) { if (!e.authLost) { toast("修改失败: " + e.message, "error"); } });
    });
  }

  $("btnSetSn").addEventListener("click", function () {
    var v = $("inSn").value.trim();
    if (!/^\d{14}$/.test(v)) { toast("SN 必须为 14 位数字", "warn"); return; }
    doSetBaseband("/baseband/set_sn", "sn", v, "SN").then(function () { $("inSn").value = ""; });
  });
  $("btnSetImei").addEventListener("click", function () {
    var v = $("inImei").value.trim();
    if (!/^\d{15}$/.test(v)) { toast("IMEI 必须为 15 位数字", "warn"); return; }
    doSetBaseband("/baseband/set_imei", "imei", v, "IMEI").then(function () { $("inImei").value = ""; });
  });
  $("btnSetWifi").addEventListener("click", function () {
    var v = normMac($("inWifiMac").value);
    if (!v) { toast("Wi-Fi MAC 格式错误（12 位十六进制）", "warn"); return; }
    doSetBaseband("/baseband/set_wifi_mac", "wifi_mac", v, "Wi-Fi MAC").then(function () { $("inWifiMac").value = ""; });
  });
  $("btnSetLan").addEventListener("click", function () {
    var v = normMac($("inLanMac").value);
    if (!v) { toast("LAN MAC 格式错误（12 位十六进制）", "warn"); return; }
    doSetBaseband("/baseband/set_lan_mac", "lan_mac", v, "LAN MAC").then(function () { $("inLanMac").value = ""; });
  });

  /* ---------- band lock ---------- */
  function parseBandList(s) {
    var arr = String(s || "").split(",");
    var out = [];
    for (var i = 0; i < arr.length; i++) {
      var t = arr[i].replace(/^\s+|\s+$/g, "");
      if (t) { out.push(t.toUpperCase()); }
    }
    return out;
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
      $("bandSupport").textContent = r.support || "--";
      $("bandLocked").textContent = r.locked || "未锁定（全部）";
      $("bandReside").textContent = r.reside || "--";
      renderBandChips();
    }).catch(function (e) { if (!e.authLost) { toast("获取频段信息失败", "error"); } });
  }
  $("bandRefresh").addEventListener("click", refreshBand);
  $("bandSelectAll").addEventListener("click", function () {
    var cbs = document.querySelectorAll("#bandList input[type=checkbox]");
    for (var i = 0; i < cbs.length; i++) { cbs[i].checked = true; cbs[i].parentNode.classList.add("checked"); }
  });
  $("bandClearAll").addEventListener("click", function () {
    var cbs = document.querySelectorAll("#bandList input[type=checkbox]");
    for (var i = 0; i < cbs.length; i++) { cbs[i].checked = false; cbs[i].parentNode.classList.remove("checked"); }
  });
  $("bandApply").addEventListener("click", function () {
    var cbs = document.querySelectorAll("#bandList input[type=checkbox]:checked");
    var list = [];
    for (var i = 0; i < cbs.length; i++) { list.push(cbs[i].value); }
    if (!list.length) { toast("请至少选择一个频段", "warn"); return; }
    confirmDialog("确认锁定频段", "将锁定频段：" + list.join(", ") + "\n提交后会复位模组，网络将短暂中断，是否继续？").then(function (ok) {
      if (!ok) { return; }
      var btn = $("bandApply");
      btn.disabled = true;
      setBusy(true, "正在锁定频段...");
      api("/band/set_lock", { band_list: list.join(",") }).then(function (r) {
        if (r && r.result === "success") { toast("频段锁定成功", "success"); refreshBand(); }
        else { toast(errText(r), "error"); }
      }).catch(function (e) { if (!e.authLost) { toast("频段锁定失败", "error"); } })
        .then(function () { setBusy(false); btn.disabled = false; });
    });
  });

  /* ---------- cell lock ---------- */
  function renderCellStatus(s) {
    state.cell.status = s;
    $("cellNet").textContent = s.network_type || "--";
    $("cellBand").textContent = s.band ? ("B" + s.band) : "--";
    $("cellArfcn").textContent = s.arfcn || "--";
    $("cellPci").textContent = s.pci || "--";
    $("cellCi").textContent = s.ci || "--";
    $("cellCpin").textContent = s.cpin || "--";
    $("cellLockState").textContent = s.cell_lock_state === "1" ? "已锁定" : (s.cell_lock_state === "0" ? "未锁定" : "--");
    if (s.cell_lock_set) {
      var p = s.cell_lock_set.split(",");
      $("cellLockSet").textContent = "频点 " + (p[0] || "--") + " / PCI " + (p[1] === "65535" ? "--" : (p[1] || "--"));
    } else {
      $("cellLockSet").textContent = "--";
    }
  }

  function refreshCell() {
    return api("/cell/status").then(function (r) {
      if (!r || r.result !== "success") { toast(errText(r), "error"); return; }
      renderCellStatus(r);
    }).catch(function (e) { if (!e.authLost) { toast("获取小区状态失败", "error"); } });
  }
  $("cellRefresh").addEventListener("click", refreshCell);

  function fillCellForm(arfcn, pci, action) {
    if (typeof arfcn !== "undefined") { $("cellArfcnIn").value = arfcn; }
    if (typeof pci !== "undefined") { $("cellPciIn").value = pci; }
    if (typeof action !== "undefined") { $("cellLockAction").value = action; }
  }

  $("cellRestore").addEventListener("click", function () {
    var s = state.cell.status || {};
    if (s.cell_lock_state === "1" && s.cell_lock_set) {
      var p = s.cell_lock_set.split(",");
      fillCellForm(p[0] || "", p[1] === "65535" ? "" : (p[1] || ""), "1");
    } else {
      fillCellForm(s.arfcn || "", s.pci || "", "0");
    }
    toast("已填入当前设置");
  });

  $("cellApply").addEventListener("click", function () {
    var action = $("cellLockAction").value;
    var arfcn = $("cellArfcnIn").value.trim();
    var pci = $("cellPciIn").value.trim();
    if (action === "1") {
      if (!/^\d{1,6}$/.test(arfcn)) { toast("请输入 1-6 位频点数字", "warn"); return; }
      if (pci && !/^\d{1,3}$/.test(pci)) { toast("PCI 必须为 0-3 位数字", "warn"); return; }
    }
    var desc = action === "1" ? ("锁定频点 " + arfcn + (pci ? (" / PCI " + pci) : "")) : "解除小区锁定";
    confirmDialog("确认小区锁定", desc + "\n提交后会复位模组，网络将短暂中断，是否继续？").then(function (ok) {
      if (!ok) { return; }
      var btn = $("cellApply");
      btn.disabled = true;
      setBusy(true, "正在设置小区锁定...");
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

  function renderNeighbors(cells) {
    state.cell.neighborsCells = cells || [];
    var body = $("nbBody");
    body.innerHTML = "";
    if (!cells || !cells.length) {
      body.innerHTML = "<tr><td colspan=\"7\" class=\"muted center\">暂无附近小区信息</td></tr>";
      return;
    }
    cells.forEach(function (c) {
      var tr = document.createElement("tr");
      var vals = [c.ci || "--", c.band ? ("B" + c.band) : "--", c.arfcn || "--", c.pci || "--", c.tac || "--", c.rsrp ? (c.rsrp + " dBm") : "--"];
      vals.forEach(function (v) {
        var td = document.createElement("td");
        td.textContent = v;
        tr.appendChild(td);
      });
      var tdBtn = document.createElement("td");
      var btn = document.createElement("button");
      btn.className = "btn sm";
      btn.textContent = "选择";
      btn.addEventListener("click", function () {
        fillCellForm(c.arfcn || "", c.pci || "", "1");
        toast("已填入小区 " + (c.ci || ""));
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
      $("nbStatus").textContent = "搜索超时，请重试。";
      return;
    }
    state.cell.neighborsTries++;
    api("/cell/neighbors").then(function (r) {
      if (!state.cell.neighborsRunning) { return; }
      if (r && r.result === "success") {
        if (r.scanning) {
          var el = Number(r.elapsed || 0);
          var avg = Number(r.avg || 0);
          var eta = "";
          if (avg > 0) { eta = "，预计还需约 " + Math.max(1, avg - el) + " 秒"; }
          $("nbStatus").textContent = "正在搜索附近小区...（已用 " + el + " 秒" + eta + "）";
          state.cell.neighborsTimer = setTimeout(neighborPoll, 2000);
        } else {
          stopNeighborPolling();
          renderNeighbors(r.cells || []);
          if (r.cells && r.cells.length) { $("nbStatus").textContent = "共找到 " + r.cells.length + " 个附近小区。"; }
          else { $("nbStatus").textContent = "暂无附近小区信息，可点击“刷新搜索”重试。"; }
        }
      } else {
        state.cell.neighborsTimer = setTimeout(neighborPoll, 2000);
      }
    }).catch(function (e) {
      if (e.authLost) { stopNeighborPolling(); return; }
      state.cell.neighborsTimer = setTimeout(neighborPoll, 2000);
    });
  }

  $("nbRefresh").addEventListener("click", function () {
    stopNeighborPolling();
    state.cell.neighborsRunning = true;
    state.cell.neighborsTries = 0;
    $("nbStatus").textContent = "正在启动附近小区搜索...";
    $("nbRefresh").disabled = true;
    api("/cell/neighbors?force=1").then(function (r) {
      $("nbRefresh").disabled = false;
      if (!r || r.result !== "success") { stopNeighborPolling(); $("nbStatus").textContent = errText(r); return; }
      if (r.scanning) {
        $("nbStatus").textContent = "正在搜索附近小区...（已用 " + (r.elapsed || 0) + " 秒）";
        state.cell.neighborsTimer = setTimeout(neighborPoll, 2000);
      } else {
        stopNeighborPolling();
        renderNeighbors(r.cells || []);
        if (r.cells && r.cells.length) { $("nbStatus").textContent = "共找到 " + r.cells.length + " 个附近小区。"; }
        else { $("nbStatus").textContent = "暂无附近小区信息，可点击“刷新搜索”重试。"; }
      }
    }).catch(function (e) {
      $("nbRefresh").disabled = false;
      stopNeighborPolling();
      if (!e.authLost) { $("nbStatus").textContent = "启动搜索失败，请重试。"; }
    });
  });

  /* ---------- debug ---------- */
  function renderQuickAt() {
    var box = $("dbgAtQuick");
    box.innerHTML = "";
    AT_QUICK.forEach(function (cmd) {
      var b = document.createElement("button");
      b.className = "chip small";
      b.type = "button";
      b.textContent = cmd;
      b.addEventListener("click", function () {
        $("dbgAtCmd").value = cmd;
        runDebug();
      });
      box.appendChild(b);
    });
  }

  function appendDebug(cmd, r, ms) {
    var d = new Date();
    var ts = ("0" + d.getHours()).slice(-2) + ":" + ("0" + d.getMinutes()).slice(-2) + ":" + ("0" + d.getSeconds()).slice(-2);
    var lines = "[" + ts + "] > " + cmd + "\n";
    if (r && r.result === "success") {
      lines += (r.output || "(无输出)");
      if (!/\n$/.test(lines)) { lines += "\n"; }
      if (r.timeout) { lines += "[执行超时]\n"; }
      if (r.truncated) { lines += "[输出已截断]\n"; }
    } else {
      lines += "错误: " + errText(r) + "\n";
    }
    lines += "\n";
    var out = $("dbgOut");
    out.textContent = lines + out.textContent;
  }

  function runDebug() {
    var cmd, btn, path;
    if (state.debug.type === "at") {
      cmd = $("dbgAtCmd").value.trim();
      if (!cmd) { toast("请输入 AT 命令", "warn"); return; }
      if (!/^at/i.test(cmd)) { toast("AT 命令需以 AT 开头", "warn"); return; }
      btn = $("dbgAtRun");
      path = "/debug/at";
    } else {
      cmd = $("dbgShellCmd").value.trim();
      if (!cmd) { toast("请输入 Shell 命令", "warn"); return; }
      btn = $("dbgShellRun");
      path = "/debug/shell";
    }
    btn.disabled = true;
    var t0 = Date.now();
    var payload = { cmd: cmd };
    api(path, payload).then(function (r) {
      appendDebug(cmd, r, Date.now() - t0);
    }).catch(function (e) {
      if (!e.authLost) { appendDebug(cmd, { error: e.message || "network" }, 0); }
    }).then(function () { btn.disabled = false; });
  }

  $("dbgAtRun").addEventListener("click", runDebug);
  $("dbgShellRun").addEventListener("click", runDebug);
  $("dbgAtCmd").addEventListener("keydown", function (e) { if (e.key === "Enter") { e.preventDefault(); runDebug(); } });
  $("dbgClear").addEventListener("click", function () { $("dbgOut").textContent = ""; });
  $("dbgType").addEventListener("click", function (e) {
    var btn = e.target.closest ? e.target.closest(".seg-btn") : null;
    if (!btn) { return; }
    state.debug.type = btn.getAttribute("data-type");
    var all = document.querySelectorAll("#dbgType .seg-btn");
    for (var i = 0; i < all.length; i++) { all[i].classList.toggle("active", all[i] === btn); }
    $("dbgAtBox").classList.toggle("hidden", state.debug.type !== "at");
    $("dbgShellBox").classList.toggle("hidden", state.debug.type !== "shell");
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
    $("nicFuncs").textContent = r.functions || "--";
    $("nicNetState").textContent = NET_NAMES[state.nic.curNet] || "--";
    $("nicAdbState").textContent = (r.adb ? "已开启" : "已关闭") + " / " + (r.adbd ? "运行中" : "未运行");
    $("nicNetNv").textContent = r.net_nv || "--";
    $("nicEnumMode").textContent = r.usb_enum_mode || "--";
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
  $("nicRefresh").addEventListener("click", refreshNic);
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
  $("lpAvatarPick").addEventListener("click", function () { $("lpAvatarFile").click(); });
  $("lpAvatarFile").addEventListener("change", function () {
    var f = this.files && this.files[0];
    var input = this;
    if (!f) { return; }
    if (f.size > 200 * 1024) { toast("头像不能超过 200KB", "warn"); input.value = ""; return; }
    if (!/^image\/(png|jpeg)$/.test(f.type) && !/\.(png|jpe?g)$/i.test(f.name)) { toast("仅支持 PNG / JPG 图片", "warn"); input.value = ""; return; }
    setBusy(true, "正在上传头像...");
    fetch("/loginpage/avatar", {
      method: "POST",
      headers: { "Content-Type": f.type || "application/octet-stream" },
      body: f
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
    confirmDialog("恢复默认设置", "将恢复默认主题色、欢迎语、登录提示、背景纹理与默认头像，确定继续？").then(function (ok) {
      if (!ok) { return; }
      api("/loginpage/reset", {}).then(function (r) {
        if (r && r.result === "success") { toast("已恢复默认设置", "success"); loadLoginCfg(); }
        else { toast(errText(r), "error"); }
      }).catch(function (e) { if (!e.authLost) { toast("恢复默认设置失败", "error"); } });
    });
  });

  /* ---------- init ---------- */
  function init() {
    renderQuickAt();
    updateNetLabel();
    applyLoginCfg(loginCfg);
    loadLoginCfg();
    fetch("/auth/status", { cache: "no-store" }).then(function (res) { return res.json(); }).then(function (r) {
      if (r && r.result === "success") {
        setMeta(r);
        if (r.login) { showApp(); } else { showLogin(""); }
      } else {
        showLogin("");
      }
    }).catch(function () {
      showLogin("无法连接设备 :39 端口");
    });
  }

  init();
})();
