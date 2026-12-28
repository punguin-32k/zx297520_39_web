# ZX297520（MZ805）USB 内核层能力调研

采集时间：2026-12-28，设备：ZXIC ZX297520V3 / Linux 3.4.110-rt140（`#2 PREEMPT RT`）——
`/sys/class/android_usb/android0`、`/sys/dwc_usb/usbconfig`、`/sys/devices/platform/zx29_hsotg.0/gadget`
与 zte_ufi 反编译（`usb_enum_*`）综合整理。

## 1. 控制器与 gadget 框架

| 项 | 值 |
|---|---|
| UDC | `zx29_hsotg.0`（platform driver `zx29_hsotg`，dwc_otg） |
| 速度 | current_speed = high-speed，maximum_speed = high-speed，is_dualspeed = 1（USB 2.0 HS） |
| gadget 框架 | 老式 `android_usb`（sysfs，`/sys/class/android_usb/android0/`），**不是 configfs**（无 `/sys/kernel/config`） |
| 已加载模块 | `g_android`（parameters: dev_addr/host_addr）、`dwc_otg`（大量 FIFO/DMA 参数） |
| 不可用 | `/proc/config.gz`、`/proc/kallsyms`、`/proc/modules` 均不存在（无内核编译配置可读） |

## 2. 已注册的 USB function（`f_*`，即内核支持的完整集合，共 8 种）

`/sys/class/android_usb/android0/f_<name>/` 由 `android_usb_function_register()` 创建，
目录存在 = 该 function 已编进内核并注册。`functions` 逗号列表里用的名字就是这 8 个：

| function（functions 名） | sysfs 节点 | 可配置参数（当前值） |
|---|---|---|
| `adb` | `f_adb/` | 无参数 |
| `acm` | `f_acm/` | `instances`（当前 1；zte_ufi 限 0..3） |
| `diag` | `f_diag/` | 无参数 |
| `ecm` | `f_ecm/` | `ecm_instances`（1）、`ethaddr_ecm`（00:00:00:00:00:00） |
| `mass_storage` | `f_mass_storage/` | `nluns`（2）；`lun0`、`lun1` 各自 `/{cdrom,file,inquiry,nofua,ro}`（见下） |
| `mbim` | `f_mbim/` | `mbimPktNum`（只读统计） |
| `rndis` | `f_rndis/` | `ethaddr`（3c:68:04:34:1d:f1）、`manufacturer`（空）、`vendorID`（0000）、`wceis`（0）；`pktNum`/`skbNum` 只读统计 |
| `serial` | `f_serial/` | `instances_serial`（当前 2；zte_ufi 限 0..4） |

`mass_storage` 两个 LUN 的当前值（`/sys/devices/platform/zx29_hsotg.0/gadget/lunN/`）：

| LUN | cdrom | ro | inquiry | file |
|---|---|---|---|---|
| lun0（`f_mass_storage/lun` 链接到它） | 1 | 1 | `DEMO    USB SCSI CD-ROM 2.31` | （空） |
| lun1 | 0 | 0 | `DEMO    MMC Storage     2.31` | （空） |

## 3. `android_usb/android0/` 全局属性

| 属性 | 当前值 | 说明 |
|---|---|---|
| `functions` | `rndis,diag,adb,serial` | 逗号分隔的 function 名（只能是上面 8 个） |
| `enable` | `1` | 先写 0 改配置，再写 1 重新枚举 |
| `idVendor` | `19d2` | ZTE |
| `idProduct` | `0581` | debug=0581 / user=1557 / factory=0534 / amt=0201（zte_ufi 枚举时写） |
| `bcdDevice` | `0100` | zte_ufi 用 cfg `RELEASEID_TSP=0100` / `RELEASEID_USER=0101` 写入 |
| `bDeviceClass/SubClass/Protocol` | `0/0/0` | 复合设备走接口类，默认 0 |
| `bmAttributes` | `192` | 0xC0 |
| `iManufacturer` / `iProduct` | `DEMO,Incorporated` / `DEMO Mobile Boardband` | 可写 |
| `iSerial` | `1234567890ABCDEF` | 可写；`iSerial_enable=5`（用途未验证） |
| `iConfiguration` | `DEMO Configuration` | |
| `usb_enum_mode` | `0` | ZTE 私有：0=debug 1=user 2=factory 3=amt（zte_ufi `usb_modetype`/`ver_mode` 推导；写 0..3，与 functions/idProduct 配套写） |
| `suspend_state` / `state` | `0` / `CONFIGURED` | |
| `log` / `uevent` / `wakeup` | `OK` / — / — | |

切换流程（zte_ufi 实测有效，`z39webd` 已用）：`enable=0` → 写 `functions`、各 `f_*` 参数、
`usb_enum_mode`、`idProduct`、`bcdDevice` 等 → `enable=1`（USB 重枚举，网络/ADB 短暂断开）。

## 4. `dwc_usb` 私有配置（`/sys/dwc_usb/usbconfig/`）

| 节点 | 当前值 | 备注 |
|---|---|---|
| `usbPlug` | 1 | USB 插入状态 |
| `usblan0`..`usblan3` | `1,0,0,0` | 最多 4 个 usblan 网络口 |
| `netname` | `usblan0;` | 启用的网络口名（分号分隔） |
| `forcenet` | 1 | |
| `hotplug` | 1 | |
| `lstmax` | 800 | |
| `enMods` | 0 | zte_ufi 在 mass_storage(CDROM) 模式会写 `1` |
| `gpio_detect` / `chargerPlug` / `ramdumpFlag` / `set_panic` / `sysId` | 0 | |

对应 gadget 节点：`gadget/tty/ttyGS0..3`（serial/acm 的 4 个 tty）、`gadget/net/usblan0`、`gadget/lun0`、`gadget/lun1`。

## 5. zte_ufi 使用 / 读取的 NV/cfg 键（当前值）

| 键 | 当前值 | 说明 |
|---|---|---|
| `usb_modetype` | （空） | debug/user/factory/amt；空则回退 user？ |
| `ver_mode` | `1` | 0→强制 amt，2→强制 factory（优先于 usb_modetype） |
| `usb_devices_debug` | `diag,adb,serial` | debug 的 functions（+ nvnic 的 rndis 拼成 `rndis,diag,adb,serial`） |
| `usb_devices_debug_mbim` | （空） | mbim 条件满足时用它替代 |
| `usb_devices_user` | `diag,adb,serial` | user 的 functions（实际 user 模式若 mbim 条件只出 mbim） |
| `usb_devices_factory` | `serial,diag` | |
| `usb_devices_amt` | `serial,diag` | |
| `usb_serial_num_debug/user/factory/amt` | `2/2/1/2` | 写 `f_serial/instances_serial`（>4 忽略） |
| `usb_acm_num_debug` / `usb_acm_num_user` | `1` / `0` | 写 `f_acm/instances`（>3 忽略） |
| `RELEASEID_USER` / `RELEASEID_TSP` | `0101` / `0100` | 写 `bcdDevice` |
| `usb_lun_type_cdrom/debug/user` | （空） | 含 "MMC" 时启用 MMC lun |
| `usb_cdrom_lun_path` / `usb_tcard_lun_path` | 空 / `/dev/mmcblk0` | LUN 后端文件/块设备 |
| `sdcard_mode_option` | `0` | |

zte_ufi `do_usb_enum(type)`：0=mass_storage（CDROM/TCard，`enMods=1`）、1=debug、2=user、3=factory、4=amt；
每路最后统一写 `idProduct`（按 type 计算）、`bcdDevice`（按 RELEASEID）、`instances_serial`/`acm instances`。

## 6. 真机已验证的组合（z39webd `/nic/*`）

| 模式 | `usb_enum_mode` | `functions` | `idProduct` | 其他 | 结果 |
|---|---|---|---|---|---|
| 0 用户 | 1 | `rndis` | 1557 | — | 实测切换成功（USB 网卡在，无 ADB/串口） |
| 1 调试 | 0 | `rndis,diag,adb,serial` | 0581 | `instances_serial=2`、`f_acm/instances=1` | 当前模式，正常 |
| 2 仅 AT/工厂 | 2 | `serial,diag` | 0534 | `instances_serial=1` | 实测切换成功（USB 网卡/ADB 断开，需定时恢复或重启） |
| 3 AMT | 3 | `serial,diag` | 0201 | `instances_serial=2` | 实测切换成功（同上） |

## 7. 基于以上能力可扩展的「网卡配置」选项（建议）

1. **状态详情**：展示 `functions`、`idVendor/idProduct/bcdDevice`、`usb_enum_mode`、`instances_serial`、`f_acm/instances`、
   `f_rndis` 参数（ethaddr/vendorID/wceis）、`usbPlug`、`usblan0..3` 等只读信息。
2. **自定义 functions 组合**：8 个 function 自由勾选（`rndis,adb,diag,serial,acm,ecm,mbim,mass_storage`），
   需要白名单/至少保留一个可恢复组合（建议始终保留 `rndis` 或 `serial,diag`），并配合定时恢复兜底。
3. **参数配置**：`f_serial/instances_serial`(0..4)、`f_acm/instances`(0..3)、`f_rndis/{ethaddr,vendorID,wceis}`、
   `f_ecm/{ecm_instances,ethaddr_ecm}`、`idVendor/idProduct/bcdDevice/iManufacturer/iProduct/iSerial`。
4. **mass_storage 模式**：`functions=mass_storage` + `f_mass_storage/lunX/{cdrom,file,ro,inquiry,nofua}` + `dwc_usb/usbconfig/enMods=1`
   （CDROM 共享 / 把 `/dev/mmcblk0` 当 U 盘导出）。
5. **多网口**：`dwc_usb/usbconfig/usblan0..3` 与 `netname`（多 usblan 网络接口，默认只开 usblan0）。

## 8. 风险与约束

- 切换 function 组合会重枚举 USB：USB 网卡/ADB 断开 4~30 秒；若组合不含 `rndis`，USB 网卡不会恢复，
  恢复只能靠设备 Wi-Fi/ 物理重启 / 定时恢复脚本。
- `usb_enum_mode` 应与 functions/idProduct 配套（ZTE 原始流程总是同时设置三者）。
- 无 configfs、无 `/proc/config.gz`：不能通过 configfs UDC 绑定或内核配置接口做别的花样，只能用 `android_usb` sysfs。
- `iSerial_enable`、`bmAttributes`、`bDeviceClass*` 当前值可用但用途未验证，不建议在页面上开放随意修改。

## 9. 页面落地（2026-12-28 实现）

`#nic_config`「配置对应串口功能」区：5 个复选（ADB 调试 / 网卡 RNDIS / 诊断口 DIAG / 串口 SERIAL / ACM 串口，每行两个对齐表格），与「模式」下拉共用一个「提交」按钮；
选择模式时勾选自动联动为该模式标准功能（0 用户=rndis；1 调试=rndis,diag,adb,serial；2/3=serial,diag）。
后端 `POST /nic/apply`（`mode` + `adb/rndis/diag/serial/acm=0|1`）：mode 决定 `usb_enum_mode`/`idProduct`，functions 按勾选（`rndis[,diag][,adb][,serial][,acm]`，ADB 可关）；
不开放 `mass_storage`；`ecm`/`mbim` 改由「网卡类型」提供（见第 10 节）。真机验证：mode1 关 adb（`rndis,diag,serial` 10.7s，adb/adbd=false）、恢复（19.6s，adb 回）、mode0+`rndis,adb`（6.1s，adb 仍可用），测后恢复 `rndis,diag,adb,serial`。

## 10. 网卡类型切换（RNDIS / ECM / MBIM，2026-12-28 实现）

### 10.1 zte_ufi 的网卡类型选择逻辑（反编译证据）

- `sub_34818` 读 NV `select_type`：`select_ndis`→255、`select_rndis`→0、`select_mbim`→1、其它→85（没有 `select_ecm`）。
- `sub_3476C` 读 ro NV `forcenetcard_type`：`force_ndis`→0、`force_rndis`→1、`force_ecm`→2、`force_mbim`→3、`force_invalid`→255（本机 `nv getro forcenetcard_type`=`force_invalid`，数据位于只读挂载的 `/mnt/nvrofs`，`nv set` 无法修改）。
- `sub_34894` 读 `/sys/dwc_usb/usbconfig/sysId`：0=Windows，非 0=macOS/Linux。
- `sub_349C0`（usb_getUsbCfgType）：`fType==255`（未强制）时，sysId≠0→`ecm`；否则 sType==1→`mbim`（并 `sub_34970` 写 `bmAttributes=224`）；sType==255→`ndis`；sType==0→`rndis`；否则报错。fType 0/1/2/3→ndis/rndis/ecm/mbim。结果字符串写入 `byte_9BF5C`，在 debug/user 模式下作为 functions 的网卡前缀（debug 拼上 NV `usb_devices_debug`=`diag,adb,serial`；user 模式在 `force_mbim` 或 `select_mbim` 时只出 `mbim`）。
- `sub_34AD0` 选 PID：debug(TSP) 含 rndis/ecm/ndis→0581、含 mbim→PID_TSP_MBIM（NV 为空→ff00）；user 含 rndis/ecm/ndis→1557、mbim→空→ff00；factory=0534、amt=0201。

| 选择 | 生效 functions（debug 模式） | idProduct | bmAttributes | 重启持久化 |
|---|---|---|---|---|
| RNDIS | `rndis,diag,adb,serial` | 0581（user 1557） | 192 | `select_type=select_rndis` |
| MBIM | `mbim,diag,adb,serial` | ff00 | 224 | `select_type=select_mbim`（当前固件 Windows 下不可用，见 10.5） |
| ECM | `ecm,diag,adb,serial` | 0581（user 1557） | 192 | 无 NV 值，仅运行时生效（写回 select_rndis） |

### 10.2 RNDIS 与 NDIS 的区别

- RNDIS（Remote NDIS）：微软定义的 USB 网络协议，由 Linux/Android gadget 的 `f_rndis` 实现；Windows 自带 RNDIS 驱动，Linux 用 rndis_host，macOS 也可识别。本机内核已注册 `f_rndis`，是设备原本一直使用的 USB 网卡。
- NDIS：zte_ufi 里为 Windows 准备的另一种枚举分支（`select_ndis` / `force_ndis` → functions 前缀 `ndis`），但本机 `android_usb` 只注册了 8 个 function，**没有 `f_ndis`**，向 `functions` 写 `ndis,...` 无效（真机实测会被内核回退到旧配置）。两者对用户而言是同一件事（Windows 下通过 USB 上网的网卡），因此页面只提供 RNDIS / ECM / MBIM，不单独放 NDIS 开关。

### 10.3 z39webd `/nic/apply` 实现

- 新增 `net=rndis|ecm|mbim` 参数（省略时取当前网卡类型或 rndis）；勾选网卡功能时 functions 以所选网卡名开头（原本固定 `rndis`）。
- `adb_apply_all(mode, want, net)`：先 `nv set select_type=...; nv save`（rndis→select_rndis、mbim→select_mbim；ECM 写回 select_rndis 作为重启回退），再 `enable=0` → 写 `usb_enum_mode`、`idProduct`（mode 0/1 且含 mbim→ff00，否则按 mode 1557/0581/0534/0201）、`bmAttributes`（含 mbim→224，否则 192，同时修复此前测试残留的 224）、`f_serial/instances_serial=2`、`f_acm/instances=1`、`functions`、`idVendor=19d2` → `enable=1`；adb 处理不变。
- `/nic/adb` 增加 `net_type`（当前生效网卡功能，无网卡功能时回退 NV）与 `net_nv`（NV `select_type` 原值）；`changed` 判定包含 mode、functions、NV `select_type` 任一变化；`nic_funcs_is_custom` 标准组合扩展到 `<rndis|ecm|mbim>,diag,adb,serial`、`<rndis|ecm|mbim>`、`serial,diag`。
- 旧 `/nic/set_mode`、`/nic/set_adb` 兼容接口按 NV `select_type` 选择网卡功能前缀与 PID/bmAttributes，不写 NV。

### 10.4 真机验证（2026-12-28）

| 操作 | 结果 |
|---|---|
| rndis → mbim（mode1，保持 diag/adb/serial） | `functions=mbim,diag,adb,serial`、`idProduct=ff00`、`bmAttributes=224`、NV `select_mbim`，adb 约 3s 恢复 |
| mbim → ecm | `functions=ecm,diag,adb,serial`、`idProduct=0581`、`bmAttributes=192`、NV 写回 `select_rndis`，adb 在线 |
| ecm → rndis | `functions=rndis,diag,adb,serial`、`idProduct=0581`、`bmAttributes=192`、NV `select_rndis` |
| mbim 后重启（`adb shell reboot`） | 开机即按 NV 枚举：`mbim,diag,adb,serial`、ff00、bm=224、NV `select_mbim`，adb 26s 恢复，验证写 NV 持久化；随后 `/nic/apply net=rndis` 恢复默认 |
| 页面（CDP 桩） | 网卡类型下拉 RNDIS/ECM/MBIM 与「网卡（RNDIS/ECM/MBIM）」标签联动；切换网卡类型弹确认；提交 payload 含 `net`，轮询按 mode+functions+net_nv 判定成功；再提交提示「设置未发生变化」；0 异常 |

注意：Windows 主机通过 USB RNDIS 访问页面时切到 MBIM/ECM，RNDIS 网卡消失后 `192.168.100.1` 可能不可达（ECM 无 Windows 驱动；MBIM 需 Win8+ 驱动且通常不是即插即用网卡），页面会轮询超时并提示改用设备 Wi-Fi重新访问确认或切回。

### 10.5 MBIM 在 Windows 下的实测失败（2026-12-28）

- 现象：选择 MBIM 并重启后，设备按 NV `select_type=select_mbim` 正常枚举 `mbim,diag,adb,serial`、`idProduct=ff00`、`bmAttributes=224`；Windows 11 26100 枚举出 `Generic Mobile Broadband Adapter`（`cxwmbclass`，`USB\VID_19D2&PID_FF00&MI_00`），设备管理器短暂正常，网络连接中为已禁用，约 72s 后变为错误 Code 43（`CM_PROB_FAILED_POST_START`，事件日志 17:22:57 到达、17:24:09 被删除）。
- 设备内核日志（`/proc/kmsg`，设备 uptime 28.1s 处）：`mbim_setup, GET_NTB_PARAMETERS` / `RESET_FUNCTION` 反复出现，并伴随 `dwc_otg_pcd_handle_out_ep_intr ... stsphsercvd while EP0_OUT_DATA_PHASE` 与 `WARN::dwc_otg_pcd_ep_halt() Data In Tx Fifo, ep:0`；随后 `mbim_set_alt alt=1`、`mbim_open`，直到 110.1s 主机把 alt 设回 0（驱动超时失败），期间无 MBIM 控制命令应答。
- 其它证据：rootfs 没有任何进程/程序引用 `/dev/android_mbim_ctrl`、`/dev/android_mbim_data`；NV `PID_TSP_MBIM` / `PID_USER_MBIM` / `usb_devices_debug_mbim` 均为空（PID 回退为 `PID_TEST=ff00`），说明该机型没有为 MBIM 做产品配置；中兴官方 ZX297520V3 规格也只列 RNDIS/ECM。结论：当前固件 `f_mbim` 控制通道不可用（需改内核/CP 固件才能修），页面将 MBIM 标为「Windows 不可用（代码 43）」并提示。

### 10.6 页面提示改为按实际设置动态生成（2026-12-28）

- 删除 `nic_net_confirm_switch` 长文案与硬编码 SSID；确认内容由 JS 根据当前 `/nic/adb` 状态与目标设置的实际差异拼装：关闭网卡→`nic_tip_net_off`，关闭 ADB→`nic_tip_adb_off`；切换网卡类型时按目标类型与主机平台提示 `nic_tip_mbim`（MBIM 可能不可用/代码 43）或 `nic_tip_ecm_win`（Windows 无 ECM 驱动）；RNDIS↔ECM（Linux/macOS）等无风险切换不弹确认。模式单独变化而 functions 不变时不弹确认。
- 轮询超时：切换到 MBIM / Windows 下 ECM 或移除网卡时上限缩短为 8 次（其余保持 40 次），超时提示 `nic_net_timeout_lost`（不写死 SSID）。
- 验证（CDP，Windows Edge 桩）：MBIM 确认仅显示「当前固件 MBIM 可能不可用（Windows 下设备报代码 43）」；ECM 确认仅显示「ECM 在 Windows 下无驱动，USB 网卡将不可用」；仅关 ADB 提示「ADB 调试将关闭」；仅关网卡提示「USB 网卡将关闭」；模式变更+功能不变直接提交无确认；风险切换轮询 8 次超时显示新超时文案；0 JS 异常。
