# Z39WebInstaller（Windows 7+ / .NET Framework 3.5）

通过 ADB 快速把 z39ext Web 外挂（`web/hook/`，挂载在原版 Web 上）+ 39 端口后端 `z39webd` + 独立 Web 控制台「ZX297520 控制台」（`web/console/` → `/etc_ro/z39_web`，浏览器访问 `http://设备:39/`）安装到 ZX297520 设备上的 Windows 小工具。
程序为 .NET Framework 3.5（CLR v2）WinForms，Windows 7 自带运行时即可直接打开。

连接设备：优先使用 USB ADB 设备；点击「连接设备」（以及命令行 `--auto-detect` / `--auto-install` / `--auto-uninstall`）时会读取目标设备 `/proc/cpuinfo` 做硬件校验，要求同时匹配 `ARMv7`（Processor 含 ARMv7 或 CPU architecture: 7）与 `ZX297520`（Hardware 含 ZX297520，例如 `TSP ZX297520V3`），不匹配则判定设备校验失败并拒绝连接/安装（日志输出实际 Processor/Hardware 摘要）。若未发现 USB 连接的 ADB 设备且当前没有已连接的 ADB 设备，则枚举本机活动网卡的 IPv4 默认网关并探测 `<网关>:5555`，端口开放时执行 `adb connect <网关>:5555` 后重新枚举设备（日志逐条输出检测到的网关、端口探测与连接结果；例如 MZ32W 的网关地址 192.168.100.1 会尝试 192.168.100.1:5555）；若发现多个网关的 5555 端口同时开放，会弹出「选择无线 ADB 设备」窗口列出所有 `<IP>:5555` 候选让用户选择（命令行无交互模式仍自动连接全部）。设备选择弹窗（多台 ADB 设备时）及主界面右上角均提供「连接到无线adb设备」入口，可随时手动触发无线 ADB 扫描/连接，连接成功后再进入设备检测。

AT 后门唤醒（最后手段）：当 USB ADB 与无线 ADB 均未连接且系统存在串口时，安装器会列出本机串口（例如 `COM9 · AT Interface · ZXIC`，需要已安装 ZXIC/展锐 AT 驱动），GUI 弹出与多 ADB 设备选择同样式的串口选择弹窗（默认预选 AT Interface 串口），CLI 自动选择 AT 口。随后以 115200 8N1 打开串口发送 `at+rkill=99999999` 询问：返回 `OK` 判定为中早期 REMO 使用 `rkill`；返回 ERROR/CME ERROR 时再探测 `at+zkill=99999999`，成功则判定新版本使用 `zkill`。确定后依次发送：
`at+<rkill|zkill>='foo;nv set persist.adb.tcp.port 5555'`、`at+<rkill|zkill>='foo;nv set service.adb.tcp.port 5555'`、`at+<rkill|zkill>=foo;adbd &`，然后轮询本机网关 5555 端口并重新 `adb connect`、枚举设备继续检测/安装。

## 发布目录结构

```
Z39WebInstaller.exe         # 程序本体（installer/dist 生成，不入库）
Z39WebInstaller.exe.config
LICENSE                     # GNU Affero General Public License v3.0 完整协议文本（随包分发）
payload/
  bin/
    z39webd                 # build/z39webd 交叉编译产物（内置 AT 通道，无需 gsmtty）
  web/
    hook/
      js/z39ext/*.js        # web/hook/js/z39ext/*
      subpg/z39ext/*.html   # web/hook/subpg/z39ext/*
      tmpl/z39ext/*.html    # web/hook/tmpl/z39ext/*（REMO/UFI 页面模板）
    console/                # web/console/*（ZX297520 控制台，装入 /etc_ro/z39_web）
      index.html favicon.svg
      css/style.css  js/app.js  assets/head_cyan.png
adb/                        # 自备 Android platform-tools（不入库）
  adb.exe
  AdbWinApi.dll
  AdbWinUsbApi.dll
```

`adb.exe` 与 `AdbWin*.dll` 不提交到 git，发布时由 `installer/build.sh` 从环境变量 `ADB_SRC` 指定目录或 PATH 中的 platform-tools 自动拷入 `dist/adb/`（也可运行时使用 PATH 中的 `adb`）。`LICENSE` 由 `installer/build.sh` 从仓库根目录复制到 `dist/`，随发布包向所有接收者提供 AGPL-3.0 协议副本。

## 构建

```sh
cd .. && ./build.sh            # 先编译 build/z39webd
cd installer && ./build.sh     # 编译安装器 + 组装 dist/（可用 ADB_SRC=... 指定 platform-tools 目录）
```

需要 .NET SDK（`dotnet build`，`TargetFramework=net35`，通过 `Microsoft.NETFramework.ReferenceAssemblies.net35` 引用程序集）。

版本号统一维护在仓库根目录的 `version` 文件（无扩展名，内容如 `1.0.2`，可带 `v` 前缀）；`installer/build.sh` 读取它生成 `src/BuildInfo.g.cs` 并写入程序。安装器启动时会异步请求 `https://raw.githubusercontent.com/punguin-32k/zx297520_39_web/main/version`，若远端版本高于当前版本，在左侧品牌区显示「发现新版本 vX.Y.Z」并在日志中记录（网络不可用时静默忽略）。发现新版本后当前旧版本直接拒绝安装：点击「安装 Web 扩展」弹出「需要更新」提示（显示当前/最新版本与 Releases 地址，可选择立即打开发布页），命令行 `--auto-install` 同样拒绝执行并输出 `RESULT=FAIL`，卸载 / 恢复不受影响。下载地址为 `https://github.com/punguin-32k/zx297520_39_web/releases`（即使仓库尚未发布 Releases 也强制要求前往该页下载新版本）。

> `/bin/terminal_mgmt` 是设备自带的 ZTE SDK 组件，安装器不打包、不推送也不替换它（`payload/` 中不包含 terminal_mgmt）。

## 命令行模式

```sh
Z39WebInstaller.exe --help            # 输出用法、版本与 AGPL 许可证声明
Z39WebInstaller.exe --auto-detect     # 仅检测设备，结果写 installer.log
Z39WebInstaller.exe --auto-install    # 检测 + 安装，成功退出码 0
Z39WebInstaller.exe --auto-uninstall  # 卸载 / 恢复
```

日志写入 exe 同目录的 `installer.log`（末行 `RESULT=OK`/`RESULT=FAIL`），GUI 模式不受影响；所有命令行模式都会在 `installer.log` 开头写入版权与 GNU AGPL-3.0 许可证声明（同时输出到控制台），`--help` 输出用法与同一份声明并退出码 0。命令行模式仍按 `adb devices` 中的第一台设备执行（同样全程带 `-s <序列号>`），多台设备同时连接时请使用图形界面选择，或先断开多余设备。`--auto-install` 在检测设备前会同步检查远端 `version`（超时 4 秒，网络不可用时放行），发现新版本时直接拒绝安装，日志记录 GitHub Releases 地址并以 `RESULT=FAIL` 退出；squashfs 设备自动改用 NV `path_sh`/`path_ro` 重定向方式安装（见下文使用说明）；检测到 SquashFS 固件已内置/固化 z39webd 时判定为重复安装并拒绝（记录检测结果与还原提示，`RESULT=FAIL`，不改动设备；仅 `/etc_rw` 重定向安装/残留允许正常重装并自动清理重建）；其他未知 rootfs 类型同样拒绝安装（不改动设备）。

## 使用

1. 设备用 USB 连接电脑并确认 `adb devices` 可见（`adb` 驱动已装）。
2. 运行 `Z39WebInstaller.exe` → 「连接设备」：枚举 `adb devices` 中处于 `device` 状态的设备，逐台执行 `nv get imei` 获取设备标识符（不直接采用 `adb devices` 的序列号作为标识）。仅 1 台设备时直接自动选中（日志记录「仅检测到 1 台设备，自动选择: IMEI · 序列号」），多台时弹出单选框对话框「当前已连接x台设备，请选择需要连接的设备」（列表项显示 `IMEI · adb 序列号`）；连接后显示序列号、`cr_version`、`zcgmi`、rootfs 类型、SDK 识别结果（`zcgmi=SZXF` 识别为 szxf SDK，不绑定具体机型）以及「扩展 / 控制台」安装状态（SquashFS 固件已内置 z39webd/控制台时显示「已固化（固件内置）」）。支持 jffs2 / ubifs / squashfs 三种 rootfs（squashfs 使用 NV 重定向方式安装，见下文）；其他未知 rootfs 类型 rootfs 字段标红并禁用「安装 Web 扩展」按钮；取不到 IMEI 时显示「未知 IMEI · 序列号」。后续所有 adb 命令（shell/push/pull/forward）均带 `-s <所选序列号>`，单台设备时同样带 `-s`。
3. 「安装 Web 扩展」：启动时的更新检查尚未完成前按钮暂不可用（离线最多等待约 4 秒超时后放行）；若检查发现远端版本更高，点击后不会弹出安装确认框，而是弹出「需要更新」提示并引导前往 GitHub Releases 下载新版本（即使尚未发布 Releases）。否则弹出确认框「是否确认安装zte_39_web(vX.Y.Z)?」，确认后安装过程在后台线程执行、日志框随每一步实时滚动输出（开始安装、备份与目录准备、逐文件推送、重启服务、接口校验、恢复只读），不会在结束时才一次性显示。安装结束后无论成功或失败都会弹出结果提示：成功时弹出「安装成功」对话框并询问是否立即打开 39 控制台页面（默认浏览器打开 `http://<设备IP>:39/`，设备 IP 优先取无线 ADB 序列号中的主机，其次探测本机网关 39 端口），失败时弹出「安装失败」对话框显示失败原因并提示查看安装日志。执行内容：
   - `mount -o remount,rw /` 把可写的 jffs2 / ubifs rootfs 临时改为可写（仅 jffs2 / ubifs 设备执行此流程；squashfs 设备使用下方 NV 重定向流程）。
   - 备份原文件到 `/mnt/userdata/z39_bak/`（`index.html.stock`、`rm_dev.sh.stock`，只在首次备份）。
   - 推送 `payload/bin/z39webd` → `/usr/bin/z39webd`（chmod 755）。
   - 清理旧版安装器遗留的 `/sbin/terminal_mgmt` 包装脚本（若存在）；设备自带的 `/bin/terminal_mgmt` 为 ZTE SDK 组件，安装器不打包、不推送也不替换。
   - 推送 `payload/web/hook/js/z39ext/*`、`payload/web/hook/subpg/z39ext/*` → `/etc_ro/web/` 对应目录；设备存在 `/etc_ro/web/tmpl/`（REMO/UFI 原版 Web）时额外推送 `payload/web/hook/tmpl/z39ext/*` → `/etc_ro/web/tmpl/z39ext/`。
   - 推送 `payload/web/console/*`（源目录 `web/console/`）→ `/etc_ro/z39_web/`（独立 Web 控制台「ZX297520 控制台」，直接访问 `http://设备:39/`；未安装时 39 根路径返回 `not_found`）。
   - `index.html` 在 `</body>` 前注入 `<script src="js/z39ext/hook.js"></script>`（已存在则跳过）。
   - `/sbin/rm_dev.sh` 末尾追加 z39webd 开机自启段（已存在则跳过）并 `chmod 755 /sbin/rm_dev.sh`（adb push 会覆盖执行位）。原版 `/etc/rc` 中有 `sh /sbin/rm_dev.sh` 调用，改它不动 `/etc/rc`，即使脚本出问题也只会导致 z39webd 不自启，不会影响系统启动；若检测到旧版安装器写进 `/etc/rc` 的 z39webd 段会自动从 `rc.stock` 还原。
   - 以 `/usr/bin/z39webd -s /etc_ro/z39_web` 启动（服务独立控制台；旧版安装器写的不带 `-s` 的启动行会自动升级）；检测到 szxf SDK（`nv get zcgmi` 返回 `SZXF`）时自动附加 `-o szxf`（启动时把 `band_select_enable`、`cstm_webui_bandselect`、`cstm_webui_imei`、`cstm_webui_ttl` 置 0，关闭原版频段选择 / IMEI 设置 / TTL 设置，并启用 szxf 「远控配置」功能；旧启动行会自动补上 `-o szxf`）；检测到 REMO/UFI SDK 时自动附加 `-o remo`（不修改 NV，仅设置 profile `remo` 并启用 REMO DM 远控配置与“升级控制”页（检测到 FOTA 服务时）；旧启动行会自动补上 `-o remo`）；检测到 QRZL SDK（NV 含 `qrzl_*` 键，如 MZ805；不误判为 REMO/UFI）时自动附加 `-o qrzl`（不修改 NV，仅设置 profile `qrzl` 并启用 QRZL 云控配置，管控 qrzl_app / qrzl_vsim 读取的 NV；旧启动行会自动补上 `-o qrzl`），通过 `adb forward` 请求 `/auth/status` 校验版本与控制台首页，然后恢复 `mount -o remount,ro /`。
   - **SquashFS 重复安装检查**：检测设备与安装前扫描只读 squashfs 固件内置组件（`/usr/bin|/bin|/usr/sbin/z39webd`、`/etc_ro/z39_web/index.html`、`/etc/rc` 中的 z39webd 启动项、原始 Web 的 `js/z39ext/hook.js` 或已注入 hook 的 `index.html`；重定向安装生效时通过 `/etc_rw/orig_web` 检查原始 Web 避免误判）。仅当命中固件内置标记时判定为重复安装：提示栏以警告色提示禁止重复安装，点击「安装 Web 扩展」弹出「无法重复安装」对话框列出全部检测结果并拒绝安装（不执行任何写入，也不弹出安装确认框），提示刷回未集成 z39webd 的原始版本固件（还原到原始版本）；「卸载 / 恢复」也会弹出「无法卸载」并拒绝。`/etc_rw` 下的重定向安装/残留（NV `path_sh`/`path_ro` 指向 `/etc_rw`、`/etc_rw/sbin/z39webd`、含 z39webd 的 `global.sh`/`rm_dev.sh`、`/etc_rw/etc_ro/web/js/z39ext/hook.js`、`/etc_rw/etc_ro/z39_web`、`/etc_rw/z39_bak`）不再阻止安装：检测日志会注明“检测到 /etc_rw 重定向安装或残留，重装时会自动清理重建”，安装流程仍按原逻辑清理并重建 `/etc_rw/sbin`、`/etc_rw/etc_ro` 与 `/etc_rw/orig_web`；仅重定向安装生效（path_sh/path_ro 指向 `/etc_rw` 或存在 `/etc_ro/web` 重定向挂载）且无固件内置时状态显示「已安装」，可正常重装或点击「卸载 / 恢复」还原；刷过其他 rootfs 后残留的 `/etc_rw` 旧文件不会被视为已安装。
   - **SquashFS 设备（rootfs 只读）**：不执行 remount / 直接写 `/etc_ro` 流程，而是执行 `nv set path_sh=/etc_rw/sbin/`、`nv set path_ro=/etc_rw/etc_ro/` 并 `nv save`，把 `/sbin`、`/etc_ro` 重定向到 `/etc_rw`（jffs2 空间）。`/etc_rw/sbin` 与 `/etc_rw/etc_ro` 中除需修改的 `global.sh`、`rm_dev.sh`、`index.html` 与 z39ext/控制台等新增文件外，全部用软链接指回原 squashfs 文件以节省空间；`z39webd` 放 `/etc_rw/sbin/z39webd`（AT 收发内置于进程内，不需要 gsmtty 助手），控制台放 `/etc_rw/etc_ro/z39_web/`；`/etc_rw/etc_ro/web/tmpl/` 同样为真实目录（原条目软链接到 `/etc_rw/orig_web/tmpl/*`），原版 Web 存在 `tmpl/` 时推送 `tmpl/z39ext/*.html`。启动段追加到 `/etc_rw/sbin/global.sh`（开机被 `$path_sh` 加载）和 `/etc_rw/sbin/rm_dev.sh`：先 bind 挂载恢复出厂固化文件 `/etc_rw/z39_bak/default_parameter_user.z39` → `/etc_ro/default/default_parameter_user`（原 `default_parameter_user` 末尾追加 `# z39web_nv_override`、`path_sh=/etc_rw/sbin/`、`path_ro=/etc_rw/etc_ro/`；恢复出厂时 `cfg_reset()` 重读该文件，使覆盖后的路径值写回 NV，重启后安装自动恢复），再 bind 挂载 `/etc_ro/web` → `/etc_rw/orig_web`（保留原文件路径，避免软链接指回被覆盖的 `/etc_ro/web` 形成循环）与 `/etc_rw/etc_ro/web` → `/etc_ro/web`（让 Web 根硬编码为 `/etc_ro/web` 的原版 goahead 提供重定向后的目录），再启动 `/etc_rw/sbin/z39webd -s /etc_rw/etc_ro/z39_web`（szxf SDK 自动加 `-o szxf`，REMO/UFI SDK 自动加 `-o remo`，QRZL SDK 自动加 `-o qrzl`）。安装后立即重定向并启动，校验 39 端口 `/auth/status`、控制台首页以及 80 端口 `/index.html` 与 `/js/z39ext/hook.js`。
4. 「卸载 / 恢复」：杀掉 z39webd 与 terminal_mgmt，删除 `/usr/bin/z39webd`、旧版 `/sbin/terminal_mgmt`（若存在）、`/etc_ro/web/{js,subpg}/z39ext`、`/etc_ro/z39_web` 以及 `/tmp/terminal_mgmt.log`、`/tmp/terminal_mgmt.time`，并用 `/mnt/userdata/z39_bak/` 的备份还原 `index.html` 与 `/sbin/rm_dev.sh`（存在旧的 `rc.stock` 时也一并还原 `/etc/rc`）。SquashFS 设备卸载：取消 `default_parameter_user` 与两处 Web bind 挂载、停止 z39webd、从 `/etc_rw/z39_bak` 的备份恢复原 `path_sh`/`path_ro` 并 `nv save`，删除 `/etc_rw/{sbin,etc_ro,orig_web,z39_bak}`，squashfs 原始文件保持未改动。

## 界面与版本

GUI 启动时首先弹出标题为「公告」的模态窗口：顶部以红框红字加粗的重要提示条突出显示“本软件不会修改或自动开启远控/升级/二次认证，安装后显示已启用系固件本身或商家/第三方预装”，下方依次为免责声明与 GNU AGPL-3.0 开源协议声明。免责声明说明本软件仅写入 ZTE_39_WEB 扩展程序文件及安装必需的启动/挂载配置（如注入网页脚本、写入自启动项、SquashFS 设备的 NV 路径重定向），不会修改设备中与远控、升级、二次认证等功能相关的既有参数或开关状态；安装后若在网页中看到“远控配置 / DM / MQTT / 二次认证 / 升级控制”等状态为“已启用”，说明设备当前固件本身默认开启或已被商家/第三方预装修改，并非本软件所致；这些状态只有用户在网页中主动点击开关、保存或修改配置后才会改变；同时包含第三方开源项目与中兴及运营商无关、风险自担及合法使用提示。底部复选框「我已阅读并接受以上内容」未勾选前「确认」按钮保持禁用，勾选后才能点击「确认」进入主界面；直接关闭窗口或按 Esc 则退出程序。公告内容使用轻量 Markdown 子集渲染（`**加粗**`、`__下划线__`、`!!红字!!`，支持嵌套，并兼容 `<u>…</u>` / `<red>…</red>`），仅在关键表述上少量使用加粗、下划线与红字。命令行模式（`--auto-*` / `--help`）不显示该弹窗，仅输出许可证声明。

界面采用与 39 登录页一致的深青主题风格：左侧为带斜纹的品牌区（显示连接状态、设备序列号/固件摘要与版本信息）；右侧为固定设备信息字段（设备序列号、zcgmi、rootfs 类型、原版 Web、固件版本、SDK 类型、扩展状态、控制台状态）与唯一的多行日志框。每次启动时日志框首先输出版权与 GNU AGPL-3.0 许可证声明（版权声明、无担保声明与协议地址）；右侧功能顶栏右上角设有「关于」按钮，点击弹出关于对话框：显示程序名称与版本、完整许可证声明文本框、开源协议名称与协议文档地址链接（`https://github.com/punguin-32k/zx297520_39_web/blob/main/LICENSE`）及随包 LICENSE 文件说明。未连接时字段显示 `--`、安装/卸载按钮禁用；点击「连接设备」后：仅 1 台设备时直接自动选中并填充字段；多台设备时弹出与主题一致的单选设备弹窗（标题为「当前已连接x台设备，请选择需要连接的设备」，选项显示 `IMEI · adb 序列号`，默认选中第一台，支持单击选择、双击或 Enter 连接、Esc 取消），确认后填充字段并在日志框记录 `检测成功: IMEI · 序列号`。

点击「安装 Web 扩展」时弹出确认框「是否确认安装zte_39_web(vX.Y.Z)?」，安装日志在后台线程中实时输出并自动滚动到最新一行。安装器版本号取自仓库根目录 `version` 文件（当前 `1.0.2`，格式 `vx.x.x`；`build.sh` 生成 `src/BuildInfo.g.cs`），显示在窗口标题与左侧品牌区底部「安装器 v1.0.2」；启动时异步拉取仓库远端 `version` 检查更新，若远端版本更高则在左侧显示「发现新版本 vX.Y.Z」并写入日志，同时提示栏变为「发现新版本 vX.Y.Z，当前版本已停止安装，请前往 GitHub Releases 下载新版本」，点击「安装 Web 扩展」弹出「需要更新」对话框（可一键打开 `https://github.com/punguin-32k/zx297520_39_web/releases`）。

## 适配的 SDK 差异（web/hook）

- **MZ805 / QRZL SDK**（识别特征：`nv show` 含多条 `qrzl_*` 键，如 `qrzl_version=v1.1_20250917`、`qrzl_ota=1`、`qrzl_cloud_*`、`qrzl_limit_*` 等，或 `nv get qrzl_version` 非空；原版 Web 为 `js/ext/menu.js` 结构而非 UFI `tmpl/`/`js/config/ufi/menu.js`；MZ805 虽含 `/sbin/zte_ufi`，但命中 QRZL 特征时不会误判为 REMO/UFI SDK；SDK 字段显示 `ZX297520 QRZL SDK`，安装器自动附加 `-o qrzl`）：侧栏 = 省电/路由/防火墙/5 个扩展页/其他（原版 OTA/FOTA/USSD/DDNS 项由注入隐藏）；「远控配置」页为“QRZL云控配置”：程序状态显示探测到的 `qrzl_app`（普通，`/mnt/oem/bin/qrzl_app`、`/bin/qrzl_app` 等）或 `qrzl_vsim`（云卡，`/mnt/oem/bin/qrzl_vsim` 等）与 `qrzl_version`，按本机 NV 模板键（`qrzl_*`/`vsim_*`）与 qrzl_app/qrzl_vsim 二进制引用键的并集动态显示并保存：云控协议 `qrzl_cloud_protocol_type`（`NONE`/`HTTP`/`MQTT`/`XUNYOU_MQTT`/`XLX`/`HMM_MQTT`/`QC_HTTP_POST`/`CS_HTTP`）、上报类型 `qrzl_cloud_http_request_type`（`QICHENG`/`XUNJI`/`MY`/`LD`/`JIULING`/`XINPU`/`XUNYOU`）、HTTP 请求地址 `qrzl_cloud_http_path`、请求间隔 `qrzl_cloud_request_interval_time`、CS 结果上报地址 `qrzl_cloud_http_cs_result_path`、MQTT 类型（`MQTT_TYPE_1`/`KY`/`XUNYOU`）/服务器/用户名/密码 `qrzl_cloud_mqtt_*`、云卡平台服务器/端口 `vsim_cloud_ip`/`vsim_cloud_port`（仅 `qrzl_vsim` 变体显示）、二次认证开关 `qrzl_cloud_authentic_switch`、断开用户网络 `qrzl_user_net_disconn`、频段自动切换 `qrzl_lte_band_auto_switch`、上下行限速 `qrzl_limit_down_speed`/`qrzl_limit_up_speed`、OTA 检测地址 `qrzl_ota_check_update_status_url`；启用/禁用保存在 `/etc_rw/z39_qrzl.conf`（`enabled=1/0`），保存时写 NV + `nv save` 并重启 `qrzl_app`/`qrzl_vsim`，开机后禁用延时 15 秒查杀（过早查杀会导致 MZ805 反复重启），启用延时 8 秒检查拉起；不修改 `jh_*` 等其他组件 NV；设备控制地址 `devcontrol.szqrzl.com`（`/api/device_push/status`）写死在程序中，无法通过 NV 修改（详见根目录 README「QRZL 云控配置」）。
- **szxf SDK**（`nv get zcgmi` = `SZXF`，如 F231）：侧栏 = 省电/路由/防火墙/5 个扩展页/远控配置/其他；TTL 设置改由 z39web 的「模组设置」页提供（`/ttl/status`、`/ttl/set`，持久化到 `/etc_rw/z39web_ttl`）；「远控配置」页仅在 z39webd 以 `-o szxf` 运行时出现（原版 Web 外挂在探测到 `GET :39/optimize/status` 返回 `profile=szxf` 后动态注册 `#remote_config` 路由与菜单，独立控制台显示「远控配置」标签页），页面上方“程序状态”按 `/bin/terminal_mgmt` 是否存在显示“远控程序可用，当前远控受到支持”或“远控文件不存在”（`/remote/status` 的 `available` 字段）；运行状态分“未运行 / 启动中（启动后 3 秒宽限期）/ 运行中|PID xxxx”，`ps` 结果直接显示在运行状态区域内；保存 NV `terminal_mgmt_enable`（是否启用远程控制程序）、`TM_SERVER_NAME`（服务器域名）、`URI_FIELD`（服务器地址）、`TM_SERVER_PORT`（服务器端口）后立即启动/停止 `/bin/terminal_mgmt`（`enabled=1` 先停旧进程再起新进程使新配置生效，`enabled=0` 立即停止），无需重启；通过 `daemon/tm.c` 的 pty supervisor（`z39webd --tm-supervise`/`tm_start`）在 pty 中启动设备自带的 `/bin/terminal_mgmt` 并捕获 stdout/stderr 到 `/tmp/terminal_mgmt.log`（64KB 上限），页面“运行输出”展示末尾 4KB（`/remote/status` 的 `log` 字段），开机时原厂 `/etc/rc` 直接启动的 `/bin/terminal_mgmt` 会在 z39webd 启动约 3 秒后被 `remote_boot_adopt` 接管（停止后以 pty supervisor 重启）以继续捕获；未带 `-o szxf` 时接口返回 `not_supported` 且页面不显示入口。
  `hook.js` 在 z39ext 工具页与原版高级设置侧栏统一隐藏原版 OTA/FOTA、USSD、DDNS 项（由扩展页替代）；检测原版路由表是否含 `#band_selection` 时再隐藏原版重复入口（`#frmAtCmd` AT 命令框、`.setImei` IMEI 设置、`.setTTLForm` TTL 设置、「基带调试」标题、各页面侧栏的「频段选择」链接）；安装器同时给 z39webd 加 `-o szxf` 把 `band_select_enable`、`cstm_webui_bandselect`、`cstm_webui_imei`、`cstm_webui_ttl` 置 0 并启用远控配置。
- **REMO / UFI SDK**（如 R1869X，squashfs）：原版 Web 使用 `js/config/ufi/menu.js`（父级 `#device_setting`）与 `tmpl/*.html` 页面，侧栏 `.nav_right` 写在各模板里。`hook.js` 识别到路由表含 `#device_setting` 后切换为 REMO 路由在「高级设置」侧栏追加菜单（插在防火墙/NAT 之后）并隐藏原版升级/USSD/DDNS 项，使用 `tmpl/z39ext/*.html` 页面模板（侧栏复刻原版并同样不含这三项）；`z39webd` 内置 AT 通道（`daemon/at.c` 按 SysV 消息队列协议直连 farps，不依赖 `/bin/gsmtty` 或 `libatutils.so`），AT / 频段 / 小区 / 调试 / 网卡接口全部可用；模组 SN 采用 NV 优先、AT 回退（REMO 取 NV `remo_board_sn`，标准设备回退 `AT+BOARDNUM?`），SN 输入与校验放宽为 14~32 位字母数字；MAC 采用 NV 优先、AT 回退（`wifi_mac`/`remo_wifi_mac`/`m_wifi_mac`、`remo_lan_mac`/`lan_mac`，AT 回退 `AT+MAC?`/`AT+RWIFIMAC?`/`AT+MAC2?`，无独立 LAN MAC 时回退 `wifi_mac`）。写入时 REMO 的 SN 写 nvro item 60 并同步 NV `remo_board_sn`/`remo_sn`，Wi-Fi/LAN MAC 写 `AT+MAC=`/`AT+MAC2=`、NV `wifi_mac`/`m_wifi_mac` 与 `/etc_rw/wifimac` 两行文件（第一行 Wi-Fi MAC、第二行第二 MAC），IMEI 写 nvro item 0 并同步 NV `imei`，重启后生效。远控配置页在 REMO 上以 `-o remo` 启动时开放（安装器自动附加 `-o remo`；`/optimize/status` 返回 `profile:"remo"`、`remote:"remo"`；未带 `-o remo` 时接口返回 `not_supported` 且页面不显示入口）：`tmpl/z39ext/*.html` 侧栏静态包含 `#fota_config`（升级控制，位于前）与 `#remote_config` 项（当前页带 `class="active"`，未启用远控/未检测到 FOTA 服务时由 `hook.js` 隐藏），页面映射 `remo_dm_switch`（启用 1/禁用 0）、`remo_dm_request_host`、`remo_dm_request_path`、`remo_dm_request_port`，并同步 `remo_dm_main_enable`（`zte_ufi` 的 DM 线程仅在其值不为 `1` 时启动，默认 0 即已运行；保存时启用写 `0`、禁用写 `1`），`nv save` 持久化后重启设备生效；程序状态显示“DM 服务可用（早期/中期/晚期 REMO-X）”，运行状态按 `/proc/sysvipc/msg` 对应队列（A 5468 / B、C 5469；外部 DM 按 `remo_dm_main`）判定，日志为 `/proc` 快照（进程 cmdline/status/wchan/线程 + 队列行），未运行绿色、运行中红色。新版 REMO 固件（MZ32S / MZ32W，标准 ZTE Web + squashfs + 宿主 `/sbin/zte_mifi`）同样按 REMO 识别并自动附加 `-o remo`：安装器 `IsRemo` 判定为 `!IsSzxf` 且非 QRZL SDK（NV 不含 `qrzl_*` 键）且（`nv get remo_board_sn` 非空 / 存在 `/etc_ro/web/tmpl` / 存在 `/sbin|/bin` 下 `zte_ufi`、`zte_mifi`、`zte_cpe`、`zte_dm` 任一）；此时 `hook.js` 走标准 ZTE 路由与 `subpg/z39ext/*.html` 页面（无 `tmpl/` 时安装器自动跳过模板推送）。`z39webd -o remo` 自动按宿主二进制特征识别三代（早期 A：`zte_ufi`/仅 `[REMO_dm]`；中期 B：`zte_mifi`+`libremo_*`+`/bin/remo_fota_se`/`dm switch is off`；晚期 C：`zte_mifi`+`/bin/guanghetong_ftse`），也可用 `-o remo-a`/`-o remo-b`/`-o remo-c` 强制指定。保存远控配置时：A 写 `remo_dm_switch` 与反向 `remo_dm_main_enable`；B 写 `remo_dm_switch`（0 停止内置 DM，空/非 0 运行）且 `remo_dm_main_enable=0`；C 写 `remo_dm_switch`、`remo_dm_main_enable`（启用时仅 `/etc/rc` 含外部启动项且 `/mnt/userdata/bin/remo_dm_main` 存在写 1 否则 0；禁用时若 `/etc/rc` 无外部启动项写 1 直接跳过内置 DM 线程，否则写 0 避免原厂 `/etc/rc` 复位并重启）、`remo_dm_disable`（禁用写 1 阻断上报）以及三项非空时按 `MD5("xinxun"+host+"xinxun"+path+"xinxun"+port+"566")` 计算的 `zte_wifi_pwd`（否则固件会回退内置服务器），并镜像 `/etc_rw/func_nv/*`；状态与代际详见根目录 README。检测到 REMO FOTA 服务（`/bin/guanghetong_ftse`（晚期，`/etc/rc` 中由 `remo_fota_se` 改名）或 `/bin/remo_fota_se`（中期）等）时，在「远控配置」前方显示独立的「升级控制」页（`#fota_config`，仅 `-o remo` 可用，`/optimize/status` 的 `fota` 字段为 true 时由 `hook.js` 动态注册）：显示 FOTA 服务程序/运行状态、当前版本、运行日志（仅运行中）与 NV 设置 `fota_request_host`、`fota_request_port`、`fota_updateMode`、`fota_updateIntervalDay`、`fota_allowRoamingUpdate`，保存仅写 NV 并 `nv save`（不结束/重启 FOTA 服务，避免 `zte_mifi` 每 60 秒进程监控在服务缺失时重启设备；修改服务器/端口后需重启设备生效）。检测到 MQTT 客户端（如 `/bin/remo_mqtt_dev`、`remo_mqtt`、`xinxun_mqtt_*`、`ght_mqtt_dev_xxzl`、`ctiot_mqtt_client` 或 `libmqtt_client.so`）时，页面主标题改为“DM连接配置”并在同一页面追加“MQTT连接配置”小节：读写 NV `remo_mqtt_request_host`/`port`/`username`/`password`、`remo_mqtt_report_time`、`remo_mqtt_table_first`/`loop` 并 `nv save`，保存后由 z39webd 重启 MQTT 客户端生效；因原厂 `/etc/rc` 在 `remo_mqtt_dev_enable=1` 且 `/mnt/userdata/bin/remo_mqtt_dev` 缺失时会复位该键并重启设备，禁用开关改用 `/etc_rw/z39_mqtt.conf` 保存，禁用时立即结束客户端并在开机后阻止其运行，运行日志为 `/proc` 快照（进程/fd/端口连接）。检测到二次认证客户端（如 `/bin/xinxun_auth`、`xinxun_auth_zk`）时同页追加“二次认证配置”：读写 NV `xinxun_auth_switch`（启用 1 / 禁用 0）、`auth_custom_host`、`auth_custom_path`、`auth_whitelist<remo_uicc_sim>`（当前卡槽 MAC 白名单，分号分隔）；保存时写 `auth_local_switch=0`、清理客户端插入的 iptables/ip6tables MAC DROP 规则并重启客户端，不写 `xinxun_auth_enable`/`xinxun_auth_zk_enable`（避免 /etc/rc 在 /mnt/userdata/bin 文件缺失时复位重启）；运行日志为 /proc 快照并显示认证拦截状态（`auth_local_switch=="1"` 为已开启）。hook.js 同时移除 xinxun 系列原厂模板侧栏中多余的“频段设置”链接（`<a data-trans="band_info" href="#lock_band">`，写死在 adm_lan / adm_others / firewall / wifi_sleep_mode / ota_update / lock_band 等模板）：从菜单路由表原地移除 `#lock_band`、拦截该哈希与点击并隐藏所有相关链接（由「频段锁定」页面替代）；各页帮助文案已分段简化。
- 设备 SN（`AT+BOARDNUM?`）在 F231 上为 14 位字母数字（如 `XF251402003292`），REMO 的 NV `remo_board_sn` 为 18 位（如 `JJ0505042960405103`），z39webd 与页面的 SN 校验放宽为 14~32 位字母数字（`[0-9A-Za-z]{14,32}`）。

## 已知限制

- 支持 rootfs 可 `remount,rw` 的 jffs2 设备、UBIFS 设备（尚未在真机实测）以及 squashfs 设备（安装器自动通过 NV `path_sh`/`path_ro` 重定向到 `/etc_rw` 安装并建立软链接镜像，不修改 squashfs 镜像；SquashFS 固件已内置/固化 z39webd 时禁止重复安装并弹窗提示刷回原始版本，`/etc_rw` 重定向安装/残留允许重装并自动清理重建；详见根目录 README「部署运行 → squashfs rootfs」）；其他未知 rootfs 类型不支持。
