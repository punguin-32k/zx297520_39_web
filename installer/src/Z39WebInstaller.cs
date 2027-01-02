/*
 * Z39WebInstaller - Windows installer for the zx297520_39_web web extension (z39webd, web hook and standalone console)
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
// ZX297520 z39ext web hook installer (Windows 7+ / .NET Framework 3.5)
// Builds with the .NET 3.5 csc.exe into a CLR v2 WinForms executable.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Ports;
using System.Management;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Net;
using System.Net.NetworkInformation;
using System.Net.Sockets;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Windows.Forms;

namespace Z39Web
{
    public static class Tools
    {
        public const string Version = BuildInfo.Version;
        public const string VersionUrl = "https://raw.githubusercontent.com/punguin-32k/zx297520_39_web/Build/version";
        public const string ReleasesUrl = "https://github.com/punguin-32k/zx297520_39_web/releases";
        public const string ProjectUrl = "https://github.com/punguin-32k/zx297520_39_web";
        public const string LicenseUrl = "https://github.com/punguin-32k/zx297520_39_web/blob/main/LICENSE";

        public static readonly string[] LicenseLines = new string[]
        {
            "Z39WebInstaller - Windows installer for the zx297520_39_web web extension (z39webd, web hook and standalone console)",
            "Copyright (C) punguin-32k 2010~2028",
            "",
            "This program is free software: you can redistribute it and/or modify",
            "it under the terms of the GNU Affero General Public License as published",
            "by the Free Software Foundation, either version 3 of the License, or",
            "(at your option) any later version.",
            "",
            "This program is distributed in the hope that it will be useful,",
            "but WITHOUT ANY WARRANTY; without even the implied warranty of",
            "MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the",
            "GNU Affero General Public License for more details.",
            "",
            "You should have received a copy of the GNU Affero General Public License",
            "along with this program.  If not, see <https://www.gnu.org/licenses/>.",
            "",
            "Contact us at punguin2023@163.com"
        };

        public static string LicenseNoticeText
        {
            get { return string.Join("\r\n", LicenseLines); }
        }

        /* Supported lightweight markdown in the announcement text:
         *   **text**  bold
         *   __text__  underline
         *   !!text!!  red
         * Markers may be nested (e.g. **!!__text__!!**); <u>..</u> and
         * <red>..</red> are accepted as aliases. Keep formatting sparse. */
        public static readonly string[] AnnouncementLines = new string[]
        {
            "欢迎使用 **ZTE_39_WEB**（ZX297520 Web 扩展安装器）。在继续之前，请仔细阅读以下**免责声明**与**开源协议**：",
            "",
            "**【免责声明】**",
            "1. 本软件仅用于安装 ZTE_39_WEB 扩展程序（z39webd、Web 外挂页面与独立控制台）以及安装所必需的启动/挂载配置（例如向原版网页注入脚本、写入自启动项；SquashFS 只读设备可能通过 NV 路径重定向方式安装）。除上述安装所必需的改动外，本软件**不会修改**设备中与远控、升级、二次认证等功能相关的既有参数或开关状态，也**不会自动开启任何远控服务**。",
            "2. 安装完成后，如果您在网页中看到“远控配置”“DM 连接”“MQTT 连接”“二次认证”或“升级控制”等状态显示为“已启用”，说明设备当前运行的固件本身默认开启了该功能，或者该固件在刷入时已被商家、第三方预装或修改过相关内容，**!!__并非本软件修改所致__!!**。",
            "3. 上述功能的状态__只有您在自行登录设备网页并主动点击相关开关、保存或修改配置后才会改变__。开启远控、升级或二次认证等功能可能带来安全与隐私风险，请仅在确认服务器可信的前提下自行配置并谨慎使用。",
            "4. 本软件不对设备原有固件、第三方预装内容、设备来源及使用环境作出任何担保。刷机、安装和使用本软件的**风险由您自行承担**；因设备故障、数据丢失、通信费用或违规使用等造成的损失，作者不承担任何责任。请确保您对设备拥有合法使用权，并遵守当地法律法规。",
            "5. 本软件为第三方开源项目，**与中兴通讯（ZTE）及任何运营商官方无关**；请勿将本软件用于未经授权的设备或任何违法违规用途。",
            "",
            "**【开源协议】**",
            "本软件依据 **GNU Affero General Public License v3.0（AGPL-3.0）** 发布，按“现状”提供，不附带任何明示或暗示的担保。完整协议文本见发布包内随附的 LICENSE 文件及项目仓库。",
            ""
        };

        public static string AnnouncementText
        {
            get
            {
                StringBuilder sb = new StringBuilder();
                foreach (string line in AnnouncementLines) { sb.AppendLine(line); }
                sb.Append(LicenseNoticeText);
                return sb.ToString();
            }
        }

        public static bool IsSupportedRootFs(string fs)
        {
            return fs == "jffs2" || fs == "ubifs" || fs == "squashfs";
        }

        [DllImport("kernel32.dll")]
        static extern bool AttachConsole(int dwProcessId);

        public static void WriteConsole(string s)
        {
            try { AttachConsole(-1); } catch { }
            try { Console.Out.Write(s); Console.Out.Flush(); } catch { }
        }

        public static string NormalizeVersion(string s)
        {
            if (s == null) { return ""; }
            string v = s.Trim();
            if (v.Length > 0 && (v[0] == 'v' || v[0] == 'V')) { v = v.Substring(1); }
            int cut = v.IndexOfAny(new char[] { '\r', '\n', ' ', '\t' });
            if (cut >= 0) { v = v.Substring(0, cut); }
            return v;
        }

        public static int CompareVersion(string a, string b)
        {
            string[] pa = NormalizeVersion(a).Split('.');
            string[] pb = NormalizeVersion(b).Split('.');
            int n = pa.Length > pb.Length ? pa.Length : pb.Length;
            for (int i = 0; i < n; i++)
            {
                int va = 0, vb = 0;
                if (i < pa.Length) { int.TryParse(pa[i], out va); }
                if (i < pb.Length) { int.TryParse(pb[i], out vb); }
                if (va < vb) { return -1; }
                if (va > vb) { return 1; }
            }
            return 0;
        }

        public static string BaseDir
        {
            get { return AppDomain.CurrentDomain.BaseDirectory; }
        }

        public static string FindAdb()
        {
            string local = Path.Combine(Path.Combine(BaseDir, "adb"), "adb.exe");
            if (File.Exists(local)) { return local; }
            return "adb.exe";
        }

        static int ComNumber(string p)
        {
            if (p == null) { return 99999; }
            string s = p.ToUpperInvariant();
            if (s.StartsWith("COM"))
            {
                int v;
                if (int.TryParse(s.Substring(3), out v)) { return v; }
            }
            return 99999;
        }

        // Enumerate local serial ports with friendly names from Win32_PnPEntity (COM9 · AT Interface · ZXIC etc.).
        public static List<SerialPortInfo> GetSerialPorts()
        {
            List<SerialPortInfo> result = new List<SerialPortInfo>();
            Dictionary<string, string> desc = new Dictionary<string, string>();
            Dictionary<string, string> manu = new Dictionary<string, string>();
            try
            {
                using (ManagementObjectSearcher searcher = new ManagementObjectSearcher("SELECT Name, Manufacturer FROM Win32_PnPEntity WHERE Name LIKE '%(COM%'"))
                using (ManagementObjectCollection col = searcher.Get())
                {
                    foreach (ManagementObject mo in col)
                    {
                        string name = Convert.ToString(mo["Name"]);
                        if (string.IsNullOrEmpty(name)) { continue; }
                        int a = name.LastIndexOf("(COM", StringComparison.OrdinalIgnoreCase);
                        int b = a >= 0 ? name.IndexOf(')', a) : -1;
                        if (a < 0 || b <= a) { continue; }
                        string port = name.Substring(a + 1, b - a - 1).Trim();
                        desc[port] = name.Substring(0, a).Trim();
                        try { manu[port] = Convert.ToString(mo["Manufacturer"]) ?? ""; } catch { manu[port] = ""; }
                    }
                }
            }
            catch { }
            string[] names;
            try { names = SerialPort.GetPortNames(); } catch { names = new string[0]; }
            List<string> uniq = new List<string>();
            foreach (string n in names)
            {
                if (!string.IsNullOrEmpty(n) && !uniq.Contains(n)) { uniq.Add(n); }
            }
            uniq.Sort(delegate(string x, string y)
            {
                int nx = ComNumber(x), ny = ComNumber(y);
                if (nx != ny) { return nx.CompareTo(ny); }
                return string.CompareOrdinal(x, y);
            });
            foreach (string p in uniq)
            {
                SerialPortInfo info = new SerialPortInfo();
                info.PortName = p;
                if (desc.ContainsKey(p)) { info.Description = desc[p]; }
                if (manu.ContainsKey(p)) { info.Manufacturer = manu[p]; }
                result.Add(info);
            }
            return result;
        }

        public static int PreferAtPortIndex(List<SerialPortInfo> ports)
        {
            if (ports == null) { return -1; }
            for (int i = 0; i < ports.Count; i++) { if (ports[i].LooksLikeAtPort()) { return i; } }
            return ports.Count > 0 ? 0 : -1;
        }

        public static string OneLine(string s)
        {
            if (s == null) { return ""; }
            return s.Replace("\0", "").Replace("\r", " ").Replace("\n", " ").Trim();
        }

        // IPv4 default gateways of the local computer's active NICs (for wireless ADB scanning).
        public static List<string> GetGatewayIPs()
        {
            List<string> list = new List<string>();
            try
            {
                NetworkInterface[] nics = NetworkInterface.GetAllNetworkInterfaces();
                foreach (NetworkInterface nic in nics)
                {
                    if (nic.OperationalStatus != OperationalStatus.Up) { continue; }
                    if (nic.NetworkInterfaceType == NetworkInterfaceType.Loopback || nic.NetworkInterfaceType == NetworkInterfaceType.Tunnel) { continue; }
                    IPInterfaceProperties props;
                    try { props = nic.GetIPProperties(); } catch { continue; }
                    foreach (GatewayIPAddressInformation gw in props.GatewayAddresses)
                    {
                        IPAddress a = gw.Address;
                        if (a == null || a.AddressFamily != AddressFamily.InterNetwork) { continue; }
                        string s = a.ToString();
                        if (s == "0.0.0.0" || s.StartsWith("169.254.")) { continue; }
                        if (!list.Contains(s)) { list.Add(s); }
                    }
                }
            }
            catch { }
            return list;
        }

        // Quick TCP connect probe (used before adb connect so closed gateways do not stall the scan).
        public static bool TcpPortOpen(string host, int port, int timeoutMs)
        {
            TcpClient client = null;
            try
            {
                client = new TcpClient();
                IAsyncResult ar = client.BeginConnect(host, port, null, null);
                if (!ar.AsyncWaitHandle.WaitOne(timeoutMs, false)) { return false; }
                client.EndConnect(ar);
                return true;
            }
            catch { return false; }
            finally
            {
                if (client != null) { try { client.Close(); } catch { } }
            }
        }

        // Fetch the remote version file; returns "" when offline or on any error.
        public static string FetchLatestVersion()
        {
            try
            {
                try { ServicePointManager.SecurityProtocol = (SecurityProtocolType)3072; } catch { }
                HttpWebRequest req = (HttpWebRequest)WebRequest.Create(VersionUrl);
                req.Timeout = 4000;
                req.ReadWriteTimeout = 4000;
                req.UserAgent = "Z39WebInstaller/" + Version;
                using (WebResponse resp = req.GetResponse())
                using (StreamReader sr = new StreamReader(resp.GetResponseStream(), Encoding.UTF8))
                {
                    return NormalizeVersion(sr.ReadToEnd());
                }
            }
            catch { return ""; }
        }

        public static int Run(string file, string args, out string output, int timeoutMs)
        {
            return RunIn(BaseDir, file, args, out output, timeoutMs);
        }

        public static int RunIn(string workingDir, string file, string args, out string output, int timeoutMs)
        {
            output = "";
            ProcessStartInfo psi = new ProcessStartInfo(file, args);
            psi.UseShellExecute = false;
            psi.CreateNoWindow = true;
            psi.RedirectStandardOutput = true;
            psi.RedirectStandardError = true;
            psi.WorkingDirectory = workingDir;
            StringBuilder sb = new StringBuilder();
            Process p = new Process();
            p.StartInfo = psi;
            object gate = new object();
            p.OutputDataReceived += delegate(object s, DataReceivedEventArgs e)
            {
                if (e.Data != null) { lock (gate) { sb.Append(e.Data).Append("\n"); } }
            };
            p.ErrorDataReceived += delegate(object s, DataReceivedEventArgs e)
            {
                if (e.Data != null) { lock (gate) { sb.Append(e.Data).Append("\n"); } }
            };
            try
            {
                p.Start();
                p.BeginOutputReadLine();
                p.BeginErrorReadLine();
                if (!p.WaitForExit(timeoutMs))
                {
                    try { p.Kill(); } catch { }
                    lock (gate) { sb.Append("\n[timeout]\n"); }
                    output = sb.ToString();
                    return -999;
                }
                p.WaitForExit();
                int code = p.ExitCode;
                lock (gate) { output = sb.ToString(); }
                return code;
            }
            catch (Exception ex)
            {
                output = "[exception] " + ex.Message;
                return -1;
            }
        }
    }

    public class DeviceInfo
    {
        public string Serial = "";
        public string CrVersion = "";
        public string Zcgmi = "";
        public bool IsSzxf = false;
        public bool IsQrzl = false;
        public bool IsAlk = false;
        public bool IsRemo = false;
        public string RootFs = "";
        public string RootMount = "";
        public string Sdk = "";
        public bool BandSelectionSdk = false;
        public string WebIndex = "";
        public bool Installed = false;
        public bool HasConsole = false;
        public bool BakedZ39 = false;
        public bool BakedConsole = false;
        public bool SquashRedirect = false;
        public bool SquashRedirectActive = false;
        public bool SquashRepeat = false;
        public string SquashRepeatDetail = "";
        public bool CpuOk = false;
        public string CpuSummary = "";
    }

    public delegate string WirelessChoiceDelegate(List<string> candidates);

    public class AdbDevice
    {
        public string Serial = "";
        public string Imei = "";
    }

    public class SerialPortInfo
    {
        public string PortName = "";
        public string Description = "";
        public string Manufacturer = "";
        public string DisplayLine()
        {
            string s = PortName;
            if (!string.IsNullOrEmpty(Description)) { s += " · " + Description; }
            if (!string.IsNullOrEmpty(Manufacturer)) { s += " · " + Manufacturer; }
            return s;
        }
        public string ExtraText()
        {
            string s = Description ?? "";
            if (!string.IsNullOrEmpty(Manufacturer)) { s += (s.Length > 0 ? " · " : "") + Manufacturer; }
            if (s.Length == 0) { s = "串口设备"; }
            return s;
        }
        public bool LooksLikeAtPort()
        {
            string s = (" " + (Description ?? "") + " " + (Manufacturer ?? "") + " ").ToUpperInvariant();
            return s.IndexOf("AT INTERFACE") >= 0 || s.IndexOf(" AT ") >= 0 || s.IndexOf("ZXIC") >= 0
                || s.IndexOf("ZTE") >= 0 || s.IndexOf("19D2") >= 0 || s.IndexOf("SPREADTRUM") >= 0
                || s.IndexOf("UNISOC") >= 0 || s.IndexOf("DIAG") >= 0 || s.IndexOf("MODEM") >= 0;
        }
    }

    public class Session
    {
        public string AdbPath;
        public DeviceInfo Dev;
        public List<string> Log = new List<string>();
        public Action<string> OnLog;

        public void Say(string s)
        {
            Log.Add(s);
            Action<string> cb = OnLog;
            if (cb != null) { cb(s); }
        }

        public void SayOptArg()
        {
            if (Dev == null) { return; }
            if (Dev.IsSzxf) { Say("检测到 szxf SDK (zcgmi=" + Dev.Zcgmi + ")：启动参数附加 -o szxf（运行时关闭原版频段选择 / IMEI / TTL 设置等重复功能）"); }
            else if (Dev.IsQrzl) { Say("检测到 QRZL SDK：启动参数附加 -o qrzl（启用 QRZL 云控配置）"); }
            else if (Dev.IsAlk) { Say("检测到 ALK SDK：启动参数附加 -o alk（启用 ALK 云控配置）"); }
            else if (Dev.IsRemo) { Say("检测到 REMO/UFI SDK：启动参数附加 -o remo（启用 REMO DM 远控配置）"); }
        }

        public int Adb(string args, out string output, int timeoutMs)
        {
            return Tools.Run(AdbPath, args, out output, timeoutMs);
        }

        public int Shell(string serial, string cmd, out string output)
        {
            return Tools.Run(AdbPath, "-s " + serial + " shell " + cmd, out output, 20000);
        }

        public int Shell(string serial, string cmd, out string output, int timeoutMs)
        {
            return Tools.Run(AdbPath, "-s " + serial + " shell " + cmd, out output, timeoutMs);
        }

        public List<string> ListDevices(out string raw)
        {
            List<string> list = new List<string>();
            raw = "";
            if (AdbPath == null) { AdbPath = Tools.FindAdb(); }
            int rc = Adb("devices", out raw, 15000);
            if (rc != 0) { return list; }
            string[] lines = raw.Replace("\r", "").Split('\n');
            foreach (string ln in lines)
            {
                string t = ln.Trim();
                if (t.Length == 0 || t.StartsWith("List of devices") || t.StartsWith("*")) { continue; }
                string[] parts = t.Split('\t');
                if (parts.Length >= 2 && parts[1].Trim() == "device") { list.Add(parts[0].Trim()); }
            }
            return list;
        }

        public List<AdbDevice> ListDeviceInfos(out string raw)
        {
            List<AdbDevice> infos = new List<AdbDevice>();
            List<string> devs = ListDevices(out raw);
            foreach (string serial in devs)
            {
                AdbDevice d = new AdbDevice();
                d.Serial = serial;
                string o;
                Shell(serial, "nv get imei", out o, 8000);
                string imei = FirstLine(o);
                d.Imei = AllDigits(imei) ? imei : "";
                infos.Add(d);
            }
            return infos;
        }

        public static bool IsWirelessSerial(string serial)
        {
            return !string.IsNullOrEmpty(serial) && serial.IndexOf(':') > 0;
        }

        // Scan the default gateway of each local NIC on TCP 5555 and adb connect to it.
        // When several endpoints are open and chooser != null, the caller picks one.
        public List<string> ScanWirelessGateways(Action<string> log)
        {
            return ScanWirelessGateways(log, null);
        }

        public List<string> ScanWirelessGateways(Action<string> log, WirelessChoiceDelegate chooser)
        {
            List<string> connected = new List<string>();
            Action<string> say = delegate(string s)
            {
                if (log != null) { log(s); } else { Say(s); }
            };
            List<string> gws = Tools.GetGatewayIPs();
            if (gws.Count == 0)
            {
                say("无线 ADB 扫描: 未发现可用网卡的默认网关");
                return connected;
            }
            say("无线 ADB 扫描: 检测到网关 " + string.Join(", ", gws.ToArray()));
            List<string> candidates = new List<string>();
            foreach (string gw in gws)
            {
                string addr = gw + ":5555";
                if (!Tools.TcpPortOpen(gw, 5555, 400))
                {
                    say("无线 ADB 扫描: " + addr + " 端口 5555 未开放");
                    continue;
                }
                say("无线 ADB 扫描: " + addr + " 端口 5555 开放");
                if (!candidates.Contains(addr)) { candidates.Add(addr); }
            }
            if (candidates.Count == 0)
            {
                say("无线 ADB 扫描完成: 未发现可连接的无线 ADB 设备");
                return connected;
            }
            List<string> targets = new List<string>();
            if (candidates.Count == 1)
            {
                targets.Add(candidates[0]);
            }
            else if (chooser != null)
            {
                say("无线 ADB 扫描: 发现 " + candidates.Count + " 个开放端口: " + string.Join(", ", candidates.ToArray()));
                string pick = chooser(candidates);
                if (string.IsNullOrEmpty(pick))
                {
                    say("已取消选择无线 ADB 设备");
                    return connected;
                }
                say("已选择无线 ADB 设备: " + pick);
                targets.Add(pick);
            }
            else
            {
                say("无线 ADB 扫描: 发现 " + candidates.Count + " 个开放端口，自动连接全部");
                targets.AddRange(candidates);
            }
            foreach (string addr in targets)
            {
                say("无线 ADB 扫描: " + addr + " 端口 5555 开放，正在执行 adb connect...");
                string o;
                int rc = Adb("connect " + addr, out o, 8000);
                string txt = (o ?? "").Replace("\r", "").Replace("\n", " ").Trim();
                bool ok = txt.IndexOf("connected to", StringComparison.OrdinalIgnoreCase) >= 0
                    && txt.IndexOf("cannot connect", StringComparison.OrdinalIgnoreCase) < 0
                    && txt.IndexOf("failed to connect", StringComparison.OrdinalIgnoreCase) < 0;
                if (!ok && txt.IndexOf("already connected", StringComparison.OrdinalIgnoreCase) >= 0) { ok = true; }
                if (ok)
                {
                    say("无线 ADB 连接成功: " + addr);
                    if (!connected.Contains(addr)) { connected.Add(addr); }
                }
                else
                {
                    if (txt.Length == 0) { txt = "rc=" + rc; }
                    say("无线 ADB 连接失败: " + addr + " (" + txt + ")");
                }
            }
            if (connected.Count == 0) { say("无线 ADB 扫描完成: 未发现可连接的无线 ADB 设备"); }
            else { say("无线 ADB 扫描完成: 已连接 " + string.Join(", ", connected.ToArray())); }
            return connected;
        }

        static string SerialAt(SerialPort sp, string cmd, int timeoutMs)
        {
            StringBuilder sb = new StringBuilder();
            try { sp.DiscardInBuffer(); } catch { }
            try { sp.Write(cmd + "\r\n"); }
            catch (Exception ex) { return "[write error] " + ex.Message; }
            DateTime end = DateTime.Now.AddMilliseconds(timeoutMs);
            while (DateTime.Now < end)
            {
                try
                {
                    string chunk = sp.ReadExisting();
                    if (chunk.Length > 0)
                    {
                        sb.Append(chunk);
                        string cur = sb.ToString();
                        if (cur.IndexOf("OK", StringComparison.OrdinalIgnoreCase) >= 0
                            || cur.IndexOf("ERROR", StringComparison.OrdinalIgnoreCase) >= 0)
                        {
                            Thread.Sleep(50);
                            try { sb.Append(sp.ReadExisting()); } catch { }
                            break;
                        }
                    }
                }
                catch { }
                Thread.Sleep(30);
            }
            return sb.ToString();
        }

        // Last-resort adbd wake through the AT port (rkill on early/middle REMO, zkill on late REMO).
        // Probe: at+rkill=99999999 -> OK means rkill; ERROR/CME ERROR means zkill.
        public bool WakeAdbdViaSerial(string portName, Action<string> log)
        {
            Action<string> say = delegate(string s)
            {
                if (log != null) { log(s); } else { Say(s); }
            };
            SerialPort sp = null;
            try
            {
                sp = new SerialPort(portName, 115200, Parity.None, 8, StopBits.One);
                sp.Handshake = Handshake.None;
                sp.ReadTimeout = 300;
                sp.WriteTimeout = 1500;
                sp.Encoding = Encoding.ASCII;
                try { sp.DtrEnable = true; sp.RtsEnable = true; } catch { }
                sp.Open();
                Thread.Sleep(150);
                say("AT 唤醒: 已打开串口 " + portName + " (115200 8N1)");
                string probe = SerialAt(sp, "at+rkill=99999999", 1500);
                say("AT 探测: at+rkill=99999999 -> " + Tools.OneLine(probe));
                string verb;
                bool rkillOk = probe.IndexOf("ERROR", StringComparison.OrdinalIgnoreCase) < 0
                    && probe.IndexOf("OK", StringComparison.OrdinalIgnoreCase) >= 0;
                if (rkillOk)
                {
                    verb = "rkill";
                }
                else
                {
                    verb = "zkill";
                    string probe2 = SerialAt(sp, "at+zkill=99999999", 1500);
                    say("AT 探测: at+zkill=99999999 -> " + Tools.OneLine(probe2));
                    bool zkillOk = probe2.IndexOf("ERROR", StringComparison.OrdinalIgnoreCase) < 0
                        && probe2.IndexOf("OK", StringComparison.OrdinalIgnoreCase) >= 0;
                    if (!zkillOk)
                    {
                        say("AT 唤醒: rkill/zkill 询问均无有效响应，无法确定可用的后门命令");
                        return false;
                    }
                }
                say("AT 唤醒: 判定使用 at+" + verb + " 后门命令");
                string q = "'";
                string[] cmds = new string[]
                {
                    "at+" + verb + "=" + q + "foo;nv set persist.adb.tcp.port 5555" + q,
                    "at+" + verb + "=" + q + "foo;nv set service.adb.tcp.port 5555" + q,
                    "at+" + verb + "=foo;adbd &"
                };
                for (int i = 0; i < cmds.Length; i++)
                {
                    string r = SerialAt(sp, cmds[i], 1800);
                    say("AT 发送: " + cmds[i] + " -> " + Tools.OneLine(r));
                    Thread.Sleep(120);
                }
                say("AT 唤醒: 命令已发送，adbd 正在重新启动");
                return true;
            }
            catch (Exception ex)
            {
                say("AT 唤醒失败: " + ex.Message);
                return false;
            }
            finally
            {
                if (sp != null)
                {
                    try { if (sp.IsOpen) { sp.Close(); } } catch { }
                    try { sp.Dispose(); } catch { }
                }
            }
        }

        // Poll the local NIC gateways on TCP 5555 until adbd comes up after the AT wake.
        public bool WaitForGatewayPort5555(Action<string> log, int timeoutMs)
        {
            Action<string> say = delegate(string s)
            {
                if (log != null) { log(s); } else { Say(s); }
            };
            List<string> gws = Tools.GetGatewayIPs();
            if (gws.Count == 0) { return false; }
            DateTime end = DateTime.Now.AddMilliseconds(timeoutMs);
            bool announced = false;
            while (true)
            {
                for (int i = 0; i < gws.Count; i++)
                {
                    if (Tools.TcpPortOpen(gws[i], 5555, 350)) { return true; }
                }
                if (DateTime.Now >= end) { break; }
                if (!announced)
                {
                    say("AT 唤醒: 等待网关端口 5555 就绪...");
                    announced = true;
                }
                Thread.Sleep(400);
            }
            say("AT 唤醒: 等待网关端口 5555 超时");
            return false;
        }

        static bool AllDigits(string s)
        {
            if (s == null || s.Length < 10) { return false; }
            for (int i = 0; i < s.Length; i++) { if (s[i] < '0' || s[i] > '9') { return false; } }
            return true;
        }

        public bool Detect(out string msg)
        {
            msg = "";
            if (AdbPath == null) { AdbPath = Tools.FindAdb(); }
            string raw;
            List<string> devs = ListDevices(out raw);
            bool hasUsb = false;
            for (int i = 0; i < devs.Count; i++) { if (!IsWirelessSerial(devs[i])) { hasUsb = true; break; } }
            if (!hasUsb && devs.Count == 0)
            {
                Say("未找到 USB 连接的 ADB 设备，开始扫描本机网卡网关端口 5555...");
                ScanWirelessGateways(null);
                devs = ListDevices(out raw);
            }
            if (devs.Count == 0)
            {
                List<SerialPortInfo> ports = Tools.GetSerialPorts();
                if (ports.Count > 0)
                {
                    int pi = Tools.PreferAtPortIndex(ports);
                    SerialPortInfo sp = ports[pi >= 0 ? pi : 0];
                    Say("USB ADB 与无线 ADB 均未连接，尝试通过串口 " + sp.DisplayLine() + " 执行 AT 后门唤醒（最后手段）...");
                    if (WakeAdbdViaSerial(sp.PortName, null) && WaitForGatewayPort5555(null, 8000))
                    {
                        Thread.Sleep(300);
                        ScanWirelessGateways(null);
                        devs = ListDevices(out raw);
                    }
                }
                else
                {
                    Say("USB ADB 与无线 ADB 均未连接，且未检测到可用串口，跳过 AT 后门唤醒");
                }
            }
            if (devs.Count == 0)
            {
                msg = "未找到处于 device 状态的 ADB 设备。\n请确认已安装 ADB 驱动、设备已开启 ADB 调试，或设备已开启无线 ADB（本机网卡网关端口 5555 可达）。";
                return false;
            }
            string pick = devs[0];
            for (int i = 0; i < devs.Count; i++) { if (!IsWirelessSerial(devs[i])) { pick = devs[i]; break; } }
            return DetectDevice(pick, out msg);
        }

        public bool DetectDevice(string serial, out string msg)
        {
            msg = "";
            if (AdbPath == null) { AdbPath = Tools.FindAdb(); }
            Dev = new DeviceInfo();
            Dev.Serial = serial;
            string o;
            Shell(Dev.Serial, "cat /proc/cmdline", out o);
            Shell(Dev.Serial, "cat /proc/mounts", out o);
            string mounts = o;

            // rootfs type: pick the real root mount (field 2 == "/"), skip the kernel "rootfs" pseudo mount
            Dev.RootFs = "unknown";
            string[] ml = mounts.Replace("\r", "").Split('\n');
            foreach (string ln in ml)
            {
                string[] f = ln.Trim().Split(new char[] { ' ', '\t' }, StringSplitOptions.RemoveEmptyEntries);
                if (f.Length < 3 || f[1] != "/") { continue; }
                if (f[2] == "rootfs" || f[2] == "overlay") { continue; }
                Dev.RootMount = ln.Trim();
                Dev.RootFs = f[2];
                break;
            }
            // cr_version
            Shell(Dev.Serial, "nv get cr_version", out o);
            Dev.CrVersion = FirstLine(o);
            // zcgmi: customer/platform code ("SZXF" = szxf SDK devices, not tied to one model)
            Shell(Dev.Serial, "nv get zcgmi", out o);
            Dev.Zcgmi = FirstLine(o);
            // target validation: /proc/cpuinfo must identify a ZX297520 ARMv7 SoC
            Shell(Dev.Serial, "cat /proc/cpuinfo", out o, 8000);
            string cpuinfo = o ?? "";
            string cpuProc = CpuInfoValue(cpuinfo, "Processor");
            string cpuHw = CpuInfoValue(cpuinfo, "Hardware");
            bool cpuArmv7 = CpuIsArmV7(cpuinfo);
            bool cpuZx = cpuinfo.ToLowerInvariant().IndexOf("zx297520") >= 0;
            Dev.CpuOk = cpuArmv7 && cpuZx;
            if (cpuProc.Length == 0 && cpuHw.Length == 0) { Dev.CpuSummary = "未读取到 /proc/cpuinfo"; }
            else { Dev.CpuSummary = (cpuProc.Length > 0 ? cpuProc : "-") + " / " + (cpuHw.Length > 0 ? cpuHw : "-"); }
            Say("CPU 校验" + (Dev.CpuOk ? "通过" : "失败") + ": " + Dev.CpuSummary + (Dev.CpuOk ? "" : "（要求 ZX297520 ARMv7）"));
            // web index
            Shell(Dev.Serial, "[ -f /etc_ro/web/index.html ] && echo WEB_YES || echo WEB_NO", out o);
            Dev.WebIndex = (o.IndexOf("WEB_YES") >= 0) ? "/etc_ro/web/index.html" : "";
            // sdk signature: band_selection menu entry
            Shell(Dev.Serial, "grep band_selection /etc_ro/web/js/ext/menu.js", out o);
            Dev.BandSelectionSdk = o.IndexOf("band_selection") >= 0;
            Dev.IsSzxf = Dev.Zcgmi.ToUpperInvariant() == "SZXF";
            Shell(Dev.Serial, "nv show 2>/dev/null | grep -q '^qrzl' && echo QRZL_YES || echo QRZL_NO", out o);
            bool qrzlNv = o.IndexOf("QRZL_YES") >= 0;
            if (!qrzlNv)
            {
                Shell(Dev.Serial, "nv get qrzl_version", out o);
                qrzlNv = FirstLine(o).Length > 0;
            }
            Dev.IsQrzl = !Dev.IsSzxf && qrzlNv;
            Shell(Dev.Serial, "for p in /bin/iccid_check /sbin/iccid_check /usr/bin/iccid_check /usr/sbin/iccid_check /mnt/oem/bin/iccid_check /mnt/userdata/bin/iccid_check; do [ -f \"$p\" ] && { echo ALK_YES; break; }; done", out o);
            bool alkBin = o.IndexOf("ALK_YES") >= 0;
            bool alkZcgmi = Dev.Zcgmi.ToUpperInvariant() == "ALK";
            Dev.IsAlk = !Dev.IsSzxf && !Dev.IsQrzl && (alkZcgmi || alkBin);
            Shell(Dev.Serial, "nv show 2>/dev/null | grep -q '^remo_' && echo REMO_NV_YES || echo REMO_NV_NO", out o);
            bool remoNv = o.IndexOf("REMO_NV_YES") >= 0;
            if (!remoNv)
            {
                Shell(Dev.Serial, "nv get remo_board_sn", out o);
                remoNv = FirstLine(o).Length > 0;
            }
            Dev.IsRemo = !Dev.IsSzxf && !Dev.IsQrzl && !Dev.IsAlk && remoNv;
            Dev.Sdk = Dev.IsSzxf ? "ZX297520 szxf SDK (zcgmi=SZXF)"
                : (Dev.IsQrzl ? "ZX297520 QRZL SDK"
                : (Dev.IsAlk ? "ZX297520 ALK SDK"
                : (Dev.IsRemo ? "ZX297520 REMO/UFI SDK"
                : (Dev.BandSelectionSdk ? "ZX297520 F231/band_selection SDK" : "ZX297520 DEMO SDK"))));

            // installed state: z39webd binary + boot hook
            bool bootHook = false;
            bool hasBin = false;
            bool hasConsole = false;
            if (Dev.RootFs == "squashfs")
            {
                // squashfs: everything lives under /etc_rw (jffs2) via NV path_sh/path_ro redirection
                Shell(Dev.Serial, "grep z39webd /etc_rw/sbin/global.sh 2>/dev/null", out o);
                bootHook = o.IndexOf("z39webd") >= 0;
                Shell(Dev.Serial, "if [ -x /etc_rw/sbin/z39webd ] || [ -f /etc_rw/z39blob.zip ]; then echo BIN_YES; else echo BIN_NO; fi", out o);
                hasBin = o.IndexOf("BIN_YES") >= 0;
                Shell(Dev.Serial, "if [ -f /etc_rw/etc_ro/z39_web/index.html ] || [ -f /etc_rw/z39blob.zip ]; then echo CTL_YES; else echo CTL_NO; fi", out o);
                hasConsole = o.IndexOf("CTL_YES") >= 0;
                bool rawHasConsole = hasConsole;
                ScanSquashMarkers(Dev.Serial, Dev);
                hasConsole = Dev.BakedConsole || (Dev.SquashRedirectActive && rawHasConsole);
                if (Dev.SquashRepeat)
                {
                    Say("SquashFS 重复安装检查未通过: " + SquashRepeatOneLine(Dev) + "（固件已内置 z39webd，禁止重复安装，请先还原到原始版本）");
                }
                else if (Dev.SquashRedirect || Dev.SquashRedirectActive)
                {
                    Say("SquashFS 重复安装检查通过: 未检测到固件内置 z39webd（检测到 /etc_rw 重定向安装或残留，重装时会自动清理重建）");
                }
                else
                {
                    Say("SquashFS 重复安装检查通过: 未检测到固件内置 z39webd");
                }
            }
            else
            {
                Shell(Dev.Serial, "grep z39webd /sbin/rm_dev.sh 2>/dev/null", out o);
                bootHook = o.IndexOf("z39webd") >= 0;
                Shell(Dev.Serial, "[ -x /usr/bin/z39webd ] && echo BIN_YES || echo BIN_NO", out o);
                hasBin = o.IndexOf("BIN_YES") >= 0;
                Shell(Dev.Serial, "[ -f /etc_ro/z39_web/index.html ] && echo CTL_YES || echo CTL_NO", out o);
                hasConsole = o.IndexOf("CTL_YES") >= 0;
            }
            if (Dev.RootFs == "squashfs")
            {
                Dev.Installed = Dev.BakedZ39 || (bootHook && hasBin && Dev.SquashRedirectActive);
            }
            else
            {
                Dev.Installed = bootHook && hasBin;
            }
            Dev.HasConsole = hasConsole;

            StringBuilder mb = new StringBuilder();
            mb.Append("设备: ").Append(Dev.Serial).Append("\n");
            mb.Append("固件: ").Append(Dev.CrVersion).Append("\n");
            mb.Append("CPU: ").Append(Dev.CpuOk ? "ZX297520 ARMv7 (OK)" : "校验失败").Append("  (").Append(Dev.CpuSummary).Append(")\n");
            mb.Append("rootfs: ").Append(Dev.RootFs).Append("  (").Append(Dev.RootMount).Append(")\n");
            mb.Append("Web: ").Append(Dev.WebIndex.Length > 0 ? "/etc_ro/web (OK)" : "/etc_ro/web 未找到").Append("\n");
            mb.Append("zcgmi: ").Append(Dev.Zcgmi.Length > 0 ? Dev.Zcgmi : "-").Append("\n");
            mb.Append("SDK: ").Append(Dev.Sdk).Append("\n");
            string extState = Dev.Installed ? ((Dev.RootFs == "squashfs" && Dev.BakedZ39) ? "已固化（固件内置）" : "已安装") : "未安装";
            string ctlState = hasConsole ? ((Dev.RootFs == "squashfs" && Dev.BakedConsole) ? "已固化（固件内置）" : "已安装") : "未安装";
            mb.Append("扩展: ").Append(extState).Append("\n");
            mb.Append("控制台: ").Append(ctlState);
            if (Dev.SquashRepeat)
            {
                mb.Append("\n重复安装检查: 禁止（SquashFS 设备已存在 ZTE_39_WEB，请还原到原始版本后再安装）\n");
                mb.Append(Dev.SquashRepeatDetail.TrimEnd());
            }
            msg = mb.ToString();
            if (!Dev.CpuOk)
            {
                msg = "设备校验失败：目标设备必须为 ZX297520 ARMv7。\n/proc/cpuinfo 未匹配：" + Dev.CpuSummary;
                return false;
            }
            return Dev.WebIndex.Length > 0;
        }

        static List<string> SplitOutputLines(string o)
        {
            List<string> list = new List<string>();
            if (o == null) { return list; }
            string[] lines = o.Replace("\r", "").Split('\n');
            foreach (string ln in lines)
            {
                string t = ln.Trim();
                if (t.Length > 0) { list.Add(t); }
            }
            return list;
        }

        public bool ScanSquashMarkers(string S, DeviceInfo d)
        {
            if (d == null) { return false; }
            string o;
            List<string> baked = new List<string>();
            List<string> redirect = new List<string>();
            string cmd1 = "WROOT=/etc_ro/web; " +
                "if grep -q \" /etc_ro/web \" /proc/mounts 2>/dev/null && [ -f /etc_rw/orig_web/index.html ]; then WROOT=/etc_rw/orig_web; fi; " +
                "for p in /usr/bin/z39webd /bin/z39webd /usr/sbin/z39webd; do [ -e \"$p\" ] && { echo \"BBIN:$p\"; break; }; done; " +
                "[ -f /etc_ro/z39_web/index.html ] && echo BCTL; " +
                "grep -q z39webd /etc/rc 2>/dev/null && echo BRC; " +
                "[ -f \"$WROOT/js/z39ext/hook.js\" ] && echo BHOOK; " +
                "grep -q \"z39ext/hook.js\" \"$WROOT/index.html\" 2>/dev/null && echo BINDEX; true";
            Shell(S, cmd1, out o);
            bool bakedBin = false, bakedCtl = false, bakedRc = false, bakedHook = false, bakedIndex = false;
            string bakedBinPath = "";
            foreach (string ln in SplitOutputLines(o))
            {
                if (ln.StartsWith("BBIN:")) { bakedBin = true; bakedBinPath = ln.Substring(5).Trim(); }
                else if (ln == "BCTL") { bakedCtl = true; }
                else if (ln == "BRC") { bakedRc = true; }
                else if (ln == "BHOOK") { bakedHook = true; }
                else if (ln == "BINDEX") { bakedIndex = true; }
            }
            if (bakedBin) { baked.Add("固件内置 z39webd（" + bakedBinPath + "）"); }
            if (bakedCtl) { baked.Add("固件内置独立控制台（/etc_ro/z39_web）"); }
            if (bakedRc) { baked.Add("固件启动项（/etc/rc 含 z39webd）"); }
            if (bakedHook) { baked.Add("固件 Web 外挂（js/z39ext/hook.js）"); }
            if (bakedIndex) { baked.Add("固件 Web 首页已注入 hook.js"); }

            string cmd2 = "echo \"PSH:$(nv get path_sh 2>/dev/null | tr -d '\\r\\n')\"; " +
                "echo \"PRO:$(nv get path_ro 2>/dev/null | tr -d '\\r\\n')\"; " +
                "[ -x /etc_rw/sbin/z39webd ] && echo RBIN; " +
                "[ -f /etc_rw/z39blob.zip ] && echo RBLOB; " +
                "[ -f /etc_rw/z39_bak/default_parameter_user.z39 ] && echo RBAK; " +
                "grep -q z39webd /etc_rw/sbin/global.sh 2>/dev/null && echo RGLOBAL; " +
                "grep -q z39webd /etc_rw/sbin/rm_dev.sh 2>/dev/null && echo RRMDEV; " +
                "[ -f /etc_rw/etc_ro/web/js/z39ext/hook.js ] && echo RHOOK; " +
                "[ -f /etc_rw/etc_ro/z39_web/index.html ] && echo RCTL; " +
                "grep -q \" /etc_ro/web \" /proc/mounts 2>/dev/null && echo RMOUNT; true";
            Shell(S, cmd2, out o);
            bool pshRw = false, proRw = false, rBin = false, rBlob = false, rBak = false, rGlobal = false, rRmdev = false, rHook = false, rCtl = false, rMount = false;
            foreach (string ln in SplitOutputLines(o))
            {
                if (ln.StartsWith("PSH:")) { pshRw = ln.IndexOf("/etc_rw", StringComparison.OrdinalIgnoreCase) >= 0; }
                else if (ln.StartsWith("PRO:")) { proRw = ln.IndexOf("/etc_rw", StringComparison.OrdinalIgnoreCase) >= 0; }
                else if (ln == "RBIN") { rBin = true; }
                else if (ln == "RBLOB") { rBlob = true; }
                else if (ln == "RBAK") { rBak = true; }
                else if (ln == "RGLOBAL") { rGlobal = true; }
                else if (ln == "RRMDEV") { rRmdev = true; }
                else if (ln == "RHOOK") { rHook = true; }
                else if (ln == "RCTL") { rCtl = true; }
                else if (ln == "RMOUNT") { rMount = true; }
            }
            if (pshRw || proRw) { redirect.Add("NV path_sh/path_ro 指向 /etc_rw 重定向目录"); }
            else if (rMount) { redirect.Add("/etc_ro/web 处于重定向 bind 挂载"); }
            if (rBin) { redirect.Add("/etc_rw/sbin/z39webd"); }
            if (rBlob) { redirect.Add("/etc_rw/z39blob.zip（整包压缩安装）"); }
            if (rGlobal || rRmdev) { redirect.Add("/etc_rw 启动脚本（global.sh/rm_dev.sh 含 z39webd）"); }
            if (rHook) { redirect.Add("/etc_rw 重定向 Web 外挂（js/z39ext/hook.js）"); }
            if (rCtl) { redirect.Add("/etc_rw 重定向控制台（/etc_rw/etc_ro/z39_web）"); }
            if (rBak) { redirect.Add("/etc_rw/z39_bak 备份目录"); }

            d.BakedZ39 = baked.Count > 0;
            d.BakedConsole = bakedCtl;
            d.SquashRedirect = redirect.Count > 0;
            d.SquashRedirectActive = pshRw || proRw || rMount;
            d.SquashRepeat = (d.RootFs == "squashfs") && d.BakedZ39;
            StringBuilder det = new StringBuilder();
            if (baked.Count > 0)
            {
                det.Append("固件已内置/固化：\n");
                for (int i = 0; i < baked.Count; i++) { det.Append("  · ").Append(baked[i]).Append("\n"); }
            }
            if (redirect.Count > 0)
            {
                if (det.Length > 0) { det.Append("\n"); }
                det.Append("检测到 /etc_rw 重定向安装或残留：\n");
                for (int i = 0; i < redirect.Count; i++) { det.Append("  · ").Append(redirect[i]).Append("\n"); }
            }
            d.SquashRepeatDetail = det.ToString();
            return d.SquashRepeat;
        }

        public static string SquashRepeatOneLine(DeviceInfo d)
        {
            if (d == null) { return ""; }
            if (d.BakedZ39 && d.SquashRedirect) { return "固件已内置/固化 z39webd 且存在 /etc_rw 残留"; }
            if (d.BakedZ39) { return "固件已内置/固化 z39webd 或相关组件"; }
            return "固件已内置/固化 z39webd";
        }

        public static string SquashRepeatMessage(DeviceInfo d)
        {
            StringBuilder sb = new StringBuilder();
            sb.Append("检测到当前设备为 SquashFS 只读固件，且固件已内置/固化 ZTE_39_WEB 组件，安装器已拒绝重复安装。\n\n");
            if (d != null && !string.IsNullOrEmpty(d.SquashRepeatDetail))
            {
                sb.Append(d.SquashRepeatDetail);
                sb.Append("\n");
            }
            sb.Append("SquashFS 固件只读，/etc_rw 位于小容量 jffs2 分区；对已固化固件重复安装没有意义，且会写满空间导致安装失败。\n\n");
            sb.Append("当前固件已内置/固化 z39webd，安装器无法在只读 SquashFS 中卸载它。\n");
            sb.Append("请先将设备还原到原始版本（刷回未集成 z39webd 的原始版本固件）后再安装。");
            if (d != null && d.SquashRedirect)
            {
                sb.Append("\n刷回原始版本后重新连接即可正常安装（/etc_rw 下的旧安装残留会在安装时自动清理重建，也可先点击「卸载 / 恢复」清理）。");
            }
            return sb.ToString();
        }

        public static string SquashBakedUninstallMessage(DeviceInfo d)
        {
            StringBuilder sb = new StringBuilder();
            sb.Append("检测到当前 SquashFS 固件已内置/固化 z39webd，安装器无法卸载只读固件中的内置组件。\n\n");
            if (d != null && !string.IsNullOrEmpty(d.SquashRepeatDetail))
            {
                sb.Append(d.SquashRepeatDetail);
                sb.Append("\n");
            }
            sb.Append("请将设备还原到原始版本（刷回未集成 z39webd 的原始版本固件）。");
            return sb.ToString();
        }

        static string CpuInfoValue(string cpuinfo, string key)
        {
            if (cpuinfo == null) { return ""; }
            string[] lines = cpuinfo.Replace("\r", "").Split('\n');
            foreach (string ln in lines)
            {
                int p = ln.IndexOf(':');
                if (p <= 0) { continue; }
                string k = ln.Substring(0, p).Trim();
                if (string.Equals(k, key, StringComparison.OrdinalIgnoreCase)) { return ln.Substring(p + 1).Trim(); }
            }
            return "";
        }

        static bool CpuIsArmV7(string cpuinfo)
        {
            string low = (cpuinfo ?? "").ToLowerInvariant();
            if (low.IndexOf("armv7") >= 0) { return true; }
            if (cpuinfo == null) { return false; }
            string[] lines = cpuinfo.Replace("\r", "").Split('\n');
            foreach (string ln in lines)
            {
                int p = ln.IndexOf(':');
                if (p <= 0) { continue; }
                if (!ln.Substring(0, p).Trim().Equals("cpu architecture", StringComparison.OrdinalIgnoreCase)) { continue; }
                string v = ln.Substring(p + 1).Trim();
                if (v == "7" || v.StartsWith("7 ")) { return true; }
            }
            return false;
        }

        static string FirstLine(string s)
        {
            if (s == null) { return ""; }
            string[] a = s.Replace("\r", "").Split('\n');
            foreach (string x in a) { if (x.Trim().Length > 0) { return x.Trim(); } }
            return "";
        }

        static string FindPayload()
        {
            string p = Path.Combine(Tools.BaseDir, "payload");
            return p;
        }

        public bool Install(out string err)
        {
            err = "";
            if (Dev == null) { err = "请先检测设备"; return false; }
            if (!Dev.CpuOk)
            {
                err = "设备校验失败：目标设备必须为 ZX297520 ARMv7（/proc/cpuinfo 未匹配：" + Dev.CpuSummary + "）";
                return false;
            }
            string S = Dev.Serial;
            string payload = FindPayload();
            if (!File.Exists(Path.Combine(Path.Combine(payload, "bin"), "z39webd")))
            {
                err = "缺少 payload/bin/z39webd（请把发布包完整解压）";
                return false;
            }
            if (!File.Exists(Path.Combine(Path.Combine(Path.Combine(payload, "web"), "console"), "index.html")))
            {
                err = "缺少 payload/web/console（ZX297520 控制台前端，请把发布包完整解压）";
                return false;
            }
            if (!Tools.IsSupportedRootFs(Dev.RootFs))
            {
                err = "当前设备 rootfs 为 " + Dev.RootFs + "，安装器尚未适配，仅支持 jffs2 / ubifs / squashfs 设备，已拒绝安装。";
                return false;
            }
            if (Dev.RootFs == "squashfs")
            {
                ScanSquashMarkers(Dev.Serial, Dev);
                if (Dev.SquashRepeat)
                {
                    err = SquashRepeatMessage(Dev);
                    return false;
                }
            }
            string o;
            string optArg = Dev.IsSzxf ? " -o szxf" : (Dev.IsRemo ? " -o remo" : (Dev.IsQrzl ? " -o qrzl" : (Dev.IsAlk ? " -o alk" : "")));
            Say("开始安装 zte_39_web(v" + Tools.Version + ")，请勿断开 USB 连接");
            if (Dev.RootFs == "squashfs") { return InstallSquashFs(S, payload, optArg, out err); }
            SayOptArg();
            // 1. remount rw
            Shell(S, "mount -o remount,rw /", out o, 20000);
            Shell(S, "cat /proc/mounts", out o);
            if (o.IndexOf("/dev/root / ") >= 0 && o.IndexOf("jffs2") >= 0 && o.IndexOf("jffs2 rw") < 0)
            {
                // retry once
                Shell(S, "mount -o remount,rw /", out o, 20000);
            }
            Say("rootfs 已尝试 remount rw");

            // 2. backup + dirs on device via sh script
            Say("正在备份原版文件并准备目录...");
            string prep = "#!/bin/sh\n" +
                "mkdir -p /mnt/userdata/z39_bak\n" +
                "[ -f /mnt/userdata/z39_bak/index.html.stock ] || cp /etc_ro/web/index.html /mnt/userdata/z39_bak/index.html.stock\n" +
                "[ -f /mnt/userdata/z39_bak/rm_dev.sh.stock ] || cp /sbin/rm_dev.sh /mnt/userdata/z39_bak/rm_dev.sh.stock\n" +
                "mkdir -p /etc_ro/web/js/z39ext /etc_ro/web/subpg/z39ext /etc_ro/z39_web /etc_ro/z39_web/css /etc_ro/z39_web/js /etc_ro/z39_web/assets /usr/bin\n" +
                "echo PREP_OK\n";
            if (!RunRemoteScript(S, "z39prep.sh", prep, out o)) { err = "准备步骤失败: " + o; return false; }
            Say("备份与目录准备完成");

            // 3. push z39webd
            Say("正在推送 z39webd...");
            if (!Push(S, Path.Combine(Path.Combine(payload, "bin"), "z39webd"), "/usr/bin/z39webd", out o)) { err = "推送 z39webd 失败: " + o; return false; }
            Shell(S, "chmod 755 /usr/bin/z39webd", out o);
            Say("z39webd 已推送 (/usr/bin/z39webd)");
            Shell(S, "if [ -f /sbin/terminal_mgmt ]; then rm -f /sbin/terminal_mgmt; echo Z39_TMWRAP_CLEANED; fi", out o);
            if (o.IndexOf("Z39_TMWRAP_CLEANED") >= 0) { Say("已移除旧版 /sbin/terminal_mgmt 包装脚本（保留设备自带 /bin/terminal_mgmt）"); }

            // 4. push web hook files
            string jsDir = Path.Combine(Path.Combine(Path.Combine(payload, "web"), "hook"), "js");
            if (Directory.Exists(Path.Combine(jsDir, "z39ext")))
            {
                foreach (string f in Directory.GetFiles(Path.Combine(jsDir, "z39ext")))
                {
                    string name = Path.GetFileName(f);
                    Say("推送 js/z39ext/" + name + " ...");
                    if (!Push(S, f, "/etc_ro/web/js/z39ext/" + name, out o)) { err = "推送 " + name + " 失败: " + o; return false; }
                }
            }
            string subDir = Path.Combine(Path.Combine(Path.Combine(payload, "web"), "hook"), "subpg");
            if (Directory.Exists(Path.Combine(subDir, "z39ext")))
            {
                foreach (string f in Directory.GetFiles(Path.Combine(subDir, "z39ext")))
                {
                    string name = Path.GetFileName(f);
                    Say("推送 subpg/z39ext/" + name + " ...");
                    if (!Push(S, f, "/etc_ro/web/subpg/z39ext/" + name, out o)) { err = "推送 " + name + " 失败: " + o; return false; }
                }
            }
            Shell(S, "[ -d /etc_ro/web/tmpl ] && echo HAS_TMPL || true", out o);
            if (o.IndexOf("HAS_TMPL") >= 0)
            {
                string tmplDir = Path.Combine(Path.Combine(Path.Combine(payload, "web"), "hook"), "tmpl");
                if (Directory.Exists(Path.Combine(tmplDir, "z39ext")))
                {
                    Shell(S, "mkdir -p /etc_ro/web/tmpl/z39ext", out o);
                    foreach (string f in Directory.GetFiles(Path.Combine(tmplDir, "z39ext")))
                    {
                        string name = Path.GetFileName(f);
                        Say("推送 tmpl/z39ext/" + name + " ...");
                        if (!Push(S, f, "/etc_ro/web/tmpl/z39ext/" + name, out o)) { err = "推送 " + name + " 失败: " + o; return false; }
                    }
                    Shell(S, "chmod 644 /etc_ro/web/tmpl/z39ext/*", out o);
                    Say("REMO/UFI 页面模板已推送 (/etc_ro/web/tmpl/z39ext)");
                }
            }
            Say("Web 外挂文件已推送");

            // 4b. push standalone console (ZX297520 控制台) to /etc_ro/z39_web
            {
                string feDir = Path.Combine(Path.Combine(payload, "web"), "console");
                string[] feFiles = new string[] { "index.html", "favicon.svg", "css/style.css", "js/app.js", "assets/head_cyan.png" };
                foreach (string rel in feFiles)
                {
                    string src = Path.Combine(feDir, rel.Replace('/', Path.DirectorySeparatorChar));
                    Say("推送 web/console/" + rel + " ...");
                    if (!Push(S, src, "/etc_ro/z39_web/" + rel, out o)) { err = "推送控制台文件 " + rel + " 失败: " + o; return false; }
                }
                Shell(S, "chmod 644 /etc_ro/z39_web/index.html /etc_ro/z39_web/favicon.svg /etc_ro/z39_web/css/style.css /etc_ro/z39_web/js/app.js /etc_ro/z39_web/assets/head_cyan.png", out o);
                Say("ZX297520 控制台已推送 (/etc_ro/z39_web)");
            }

            // 5. inject index.html (pull - edit - push)
            string tmp = Path.Combine(Path.GetTempPath(), "z39inst_" + DateTime.Now.Ticks.ToString());
            Directory.CreateDirectory(tmp);
            try
            {
                Shell(S, "grep z39ext/hook.js /etc_ro/web/index.html", out o);
                bool hasHook = o.IndexOf("z39ext/hook.js") >= 0;
                if (!hasHook)
                {
                    string localIndex = Path.Combine(tmp, "index.html");
                    if (!Pull(S, "/etc_ro/web/index.html", localIndex, out o)) { err = "拉取 index.html 失败"; return false; }
                    byte[] bytes = File.ReadAllBytes(localIndex);
                    string html = Encoding.GetEncoding(28591).GetString(bytes);
                    string tag = "<script src=\"js/z39ext/hook.js\"></script>";
                    int pos = html.LastIndexOf("</body>", StringComparison.OrdinalIgnoreCase);
                    if (pos >= 0) { html = html.Substring(0, pos) + tag + html.Substring(pos); }
                    else { html = html + tag; }
                    File.WriteAllBytes(localIndex, Encoding.GetEncoding(28591).GetBytes(html));
                    if (!Push(S, localIndex, "/etc_ro/web/index.html", out o)) { err = "写回 index.html 失败: " + o; return false; }
                    Shell(S, "chmod 644 /etc_ro/web/index.html", out o);
                    Say("index.html 已注入 hook.js");
                }
                else
                {
                    Say("index.html 已包含 hook.js，跳过注入");
                }

                // 6. boot hook via /sbin/rm_dev.sh (called by /etc/rc as: sh /sbin/rm_dev.sh)
                Shell(S, "grep z39webd /sbin/rm_dev.sh", out o);
                bool hasRm = o.IndexOf("z39webd") >= 0;
                if (!hasRm)
                {
                    string localRm = Path.Combine(tmp, "rm_dev.sh");
                    if (!Pull(S, "/sbin/rm_dev.sh", localRm, out o)) { err = "拉取 /sbin/rm_dev.sh 失败"; return false; }
                    byte[] rb = File.ReadAllBytes(localRm);
                    string rm = Encoding.GetEncoding(28591).GetString(rb);
                    string block = "\n# z39webd: 39-port API helper for the z39ext web hook\n" +
                        "if [ -x /usr/bin/z39webd ]; then\n" +
                        "    (sh -c 'trap \"\" HUP; /usr/bin/z39webd -s /etc_ro/z39_web" + optArg + " >/tmp/z39webd.log 2>&1 </dev/null &')\n" +
                        "fi\n";
                    rm = rm + block;
                    File.WriteAllBytes(localRm, Encoding.GetEncoding(28591).GetBytes(rm));
                    if (!Push(S, localRm, "/sbin/rm_dev.sh", out o)) { err = "写回 /sbin/rm_dev.sh 失败: " + o; return false; }
                    Say("/sbin/rm_dev.sh 已追加 z39webd 启动段");
                }
                else
                {
                    // upgrade older startup line: add -s /etc_ro/z39_web and the -o profile
                    string localRm = Path.Combine(tmp, "rm_dev.sh");
                    bool upgraded = false;
                    if (Pull(S, "/sbin/rm_dev.sh", localRm, out o))
                    {
                        byte[] rb2 = File.ReadAllBytes(localRm);
                        string rm2 = Encoding.GetEncoding(28591).GetString(rb2);
                        string rm2b = rm2;
                        if (rm2b.IndexOf("-s /etc_ro/z39_web") < 0 && rm2b.IndexOf("/usr/bin/z39webd >/tmp/z39webd.log") >= 0)
                        {
                            rm2b = rm2b.Replace("/usr/bin/z39webd >/tmp/z39webd.log", "/usr/bin/z39webd -s /etc_ro/z39_web >/tmp/z39webd.log");
                        }
                        if (optArg.Length > 0)
                        {
                            string ao = optArg.Trim();
                            string[] profs = new string[] { "-o szxf", "-o remo", "-o qrzl", "-o alk" };
                            foreach (string pf in profs)
                            {
                                if (ao != pf && rm2b.IndexOf(pf) >= 0) { rm2b = rm2b.Replace(pf, ao); }
                            }
                            if (rm2b.IndexOf(ao) < 0 && rm2b.IndexOf(" -s /etc_ro/z39_web >/tmp/z39webd.log") >= 0)
                            {
                                rm2b = rm2b.Replace(" -s /etc_ro/z39_web >/tmp/z39webd.log", " -s /etc_ro/z39_web" + optArg + " >/tmp/z39webd.log");
                            }
                        }
                        if (rm2b != rm2)
                        {
                            File.WriteAllBytes(localRm, Encoding.GetEncoding(28591).GetBytes(rm2b));
                            if (!Push(S, localRm, "/sbin/rm_dev.sh", out o)) { err = "写回 /sbin/rm_dev.sh 失败: " + o; return false; }
                            Say("/sbin/rm_dev.sh 启动参数已更新 (z39webd -s /etc_ro/z39_web" + optArg + ")");
                            upgraded = true;
                        }
                    }
                    if (!upgraded) { Say("/sbin/rm_dev.sh 已包含 z39webd，跳过"); }
                }
                // keep the original exec bit (adb push resets it to 644)
                Shell(S, "chmod 755 /sbin/rm_dev.sh", out o);
                // legacy: earlier installer versions appended to /etc/rc; restore the stock rc if possible
                Shell(S, "grep z39webd /etc/rc", out o);
                if (o.IndexOf("z39webd") >= 0)
                {
                    Shell(S, "if [ -f /mnt/userdata/z39_bak/rc.stock ]; then cp /mnt/userdata/z39_bak/rc.stock /etc/rc; fi; chmod 755 /etc/rc; echo RC_RESTORED", out o);
                    Say("/etc/rc 中旧版启动段已还原为原厂 rc");
                }
            }
            finally
            {
                try { Directory.Delete(tmp, true); } catch { }
            }

            // 7. restart z39webd on device
            string startSh = "#!/bin/sh\n" +
                "pkill z39webd 2>/dev/null\n" +
                "killall z39webd 2>/dev/null\n" +
                "sleep 1\n" +
                "rm -f /tmp/z39webd.lock\n" +
                "(sh -c 'trap \"\" HUP; /usr/bin/z39webd -s /etc_ro/z39_web" + optArg + " >/tmp/z39webd.log 2>&1 </dev/null &')\n" +
                "sleep 1\n" +
                "echo STARTED\n";
            Say("正在重启 z39webd 并校验服务...");
            if (!RunRemoteScript(S, "z39start.sh", startSh, out o)) { err = "启动 z39webd 失败: " + o; return false; }
            Shell(S, "ps | grep z39webd | grep -v grep", out o);
            if (o.IndexOf("z39webd") < 0)
            {
                err = "z39webd 未启动：" + o;
                return false;
            }
            Say("z39webd 已启动");

            // 8. verify API via adb forward
            string api = HttpViaForward(S, 39, "/auth/status", out o);
            if (api == null || api.IndexOf("zx297520_39_webd") < 0)
            {
                err = "接口校验失败: " + (api == null ? o : api);
                return false;
            }
            Say("接口校验通过: " + api.Trim());
            string consoleRoot = HttpViaForward(S, 39, "/", out o);
            if (consoleRoot == null || consoleRoot.IndexOf("ZX297520") < 0)
            {
                err = "控制台首页校验失败（http://设备:39/ 未返回 ZX297520 控制台）";
                return false;
            }
            Say("控制台首页校验通过 (http://<设备>:39/)");

            // 9. restore ro mount
            Shell(S, "mount -o remount,ro /", out o);
            Say("rootfs 已恢复只读挂载");
            return true;
        }

        public bool Uninstall(out string err)
        {
            err = "";
            if (Dev == null) { err = "请先检测设备"; return false; }
            if (Dev.RootFs == "squashfs")
            {
                ScanSquashMarkers(Dev.Serial, Dev);
                if (Dev.BakedZ39)
                {
                    err = SquashBakedUninstallMessage(Dev);
                    return false;
                }
                return UninstallSquashFs(out err);
            }
            string S = Dev.Serial;
            string o;
            Say("正在卸载并恢复原版文件...");
            Shell(S, "mount -o remount,rw /", out o, 20000);
            string sh = "#!/bin/sh\n" +
                "pkill z39webd 2>/dev/null\n" +
                "killall z39webd 2>/dev/null\n" +
                "killall terminal_mgmt 2>/dev/null\n" +
                "sleep 1\n" +
                "rm -f /usr/bin/z39webd /sbin/terminal_mgmt /tmp/terminal_mgmt.log /tmp/terminal_mgmt.time\n" +
                "rm -rf /etc_ro/web/js/z39ext /etc_ro/web/subpg/z39ext /etc_ro/web/tmpl/z39ext /etc_ro/z39_web\n" +
                "if [ -f /mnt/userdata/z39_bak/index.html.stock ]; then cp /mnt/userdata/z39_bak/index.html.stock /etc_ro/web/index.html; chmod 644 /etc_ro/web/index.html; fi\n" +
                "if [ -f /mnt/userdata/z39_bak/rm_dev.sh.stock ]; then cp /mnt/userdata/z39_bak/rm_dev.sh.stock /sbin/rm_dev.sh; chmod 755 /sbin/rm_dev.sh; fi\n" +
                "if [ -f /mnt/userdata/z39_bak/rc.stock ]; then cp /mnt/userdata/z39_bak/rc.stock /etc/rc; chmod 755 /etc/rc; fi\n" +
                "echo UNINSTALLED\n";
            if (!RunRemoteScript(S, "z39uninst.sh", sh, out o)) { err = "卸载失败: " + o; return false; }
            Shell(S, "mount -o remount,ro /", out o);
            Say("已卸载并恢复原始 index.html / rm_dev.sh（并删除 /etc_ro/z39_web 控制台）");
            return true;
        }

        bool InjectIndexHook(string S, string remotePath, out string err)
        {
            return InjectIndexHook(S, remotePath, remotePath, out err);
        }

        bool InjectIndexHook(string S, string remoteSrc, string remoteDst, out string err)
        {
            err = "";
            string o;
            Shell(S, "grep z39ext/hook.js " + remoteDst, out o);
            if (o.IndexOf("z39ext/hook.js") >= 0)
            {
                Say(remoteDst + " 已包含 hook.js，跳过注入");
                return true;
            }
            string tmp = Path.Combine(Path.GetTempPath(), "z39idx_" + DateTime.Now.Ticks.ToString());
            Directory.CreateDirectory(tmp);
            try
            {
                string localIndex = Path.Combine(tmp, "index.html");
                if (!Pull(S, remoteSrc, localIndex, out o)) { err = "拉取 " + remoteSrc + " 失败: " + o; return false; }
                byte[] bytes = File.ReadAllBytes(localIndex);
                string html = Encoding.GetEncoding(28591).GetString(bytes);
                string tag = "<script src=\"js/z39ext/hook.js\"></script>";
                int pos = html.LastIndexOf("</body>", StringComparison.OrdinalIgnoreCase);
                if (pos >= 0) { html = html.Substring(0, pos) + tag + html.Substring(pos); }
                else { html = html + tag; }
                File.WriteAllBytes(localIndex, Encoding.GetEncoding(28591).GetBytes(html));
                if (!Push(S, localIndex, remoteDst, out o)) { err = "写回 " + remoteDst + " 失败: " + o; return false; }
                Shell(S, "chmod 644 " + remoteDst, out o);
                Say(remoteDst + " 已注入 hook.js");
                return true;
            }
            finally
            {
                try { Directory.Delete(tmp, true); } catch { }
            }
        }

        static void CopyTree(string srcDir, string dstDir)
        {
            if (!Directory.Exists(srcDir)) { return; }
            Directory.CreateDirectory(dstDir);
            foreach (string f in Directory.GetFiles(srcDir))
            {
                File.Copy(f, Path.Combine(dstDir, Path.GetFileName(f)), true);
            }
            foreach (string d in Directory.GetDirectories(srcDir))
            {
                CopyTree(d, Path.Combine(dstDir, Path.GetFileName(d)));
            }
        }

        // Locate the bundled 7z.exe (7-Zip console, bundled because it runs on Windows 7 while
        // modern .NET helpers do not). It is shipped next to Z39WebInstaller.exe in dist/.
        public string Find7z(string payload)
        {
            string[] cands = new string[] {
                Path.Combine(Tools.BaseDir, "7z.exe"),
                Path.Combine(Path.Combine(Path.Combine(Tools.BaseDir, "tools"), "7z"), "7z.exe"),
                Path.Combine(Path.Combine(Tools.BaseDir, "7z"), "7z.exe"),
                Path.Combine(payload, "7z.exe")
            };
            foreach (string c in cands)
            {
                if (File.Exists(c)) { return c; }
            }
            return null;
        }

        // Rebuild payload/z39blob*.zip on the fly with the bundled 7z.exe when the prebuilt blob
        // is absent. Produces the same layout as blobtool did (bin/z39webd, web/hook/..., web/console/...).
        public bool PackBlob7z(string payload, bool hasTmpl, out string blobZip, out string err)
        {
            err = "";
            blobZip = "";
            string sevenZip = Find7z(payload);
            if (sevenZip == null)
            {
                err = "缺少预构建压缩包 payload/" + (hasTmpl ? "z39blob_tmpl.zip" : "z39blob.zip") +
                    "，且未找到外挂 7z.exe（应位于安装器目录或 tools/7z/ 下，请重新运行 installer/build.sh）";
                return false;
            }
            string stage = Path.Combine(Path.GetTempPath(), "z39blobstage_" + DateTime.Now.Ticks.ToString());
            try
            {
                CopyTree(Path.Combine(payload, "bin"), Path.Combine(stage, "bin"));
                string hookSrc = Path.Combine(Path.Combine(payload, "web"), "hook");
                string hookDst = Path.Combine(Path.Combine(stage, "web"), "hook");
                CopyTree(Path.Combine(Path.Combine(hookSrc, "js"), "z39ext"), Path.Combine(Path.Combine(hookDst, "js"), "z39ext"));
                CopyTree(Path.Combine(Path.Combine(hookSrc, "subpg"), "z39ext"), Path.Combine(Path.Combine(hookDst, "subpg"), "z39ext"));
                if (hasTmpl) { CopyTree(Path.Combine(Path.Combine(hookSrc, "tmpl"), "z39ext"), Path.Combine(Path.Combine(hookDst, "tmpl"), "z39ext")); }
                CopyTree(Path.Combine(Path.Combine(payload, "web"), "console"), Path.Combine(Path.Combine(stage, "web"), "console"));
                string outZip = Path.Combine(Path.GetTempPath(), "z39blob_" + DateTime.Now.Ticks.ToString() + ".zip");
                string outText;
                int rc = Tools.RunIn(stage, sevenZip, "a -tzip -mx=9 -y \"" + outZip + "\" .", out outText, 120000);
                if (rc != 0 || !File.Exists(outZip) || new FileInfo(outZip).Length < 1024)
                {
                    err = "7z.exe 打包 payload 失败 (rc=" + rc + "): " + outText.Trim();
                    try { File.Delete(outZip); } catch { }
                    return false;
                }
                blobZip = outZip;
                return true;
            }
            catch (Exception ex)
            {
                err = "7z.exe 打包 payload 异常: " + ex.Message;
                return false;
            }
            finally
            {
                try { Directory.Delete(stage, true); } catch { }
            }
        }

        public bool InstallSquashFs(string S, string payload, string optArg, out string err)
        {
            err = "";
            string o;
            SayOptArg();
            Say("检测到 SquashFS rootfs：通过 NV path_sh/path_ro 重定向到 /etc_rw（jffs2 空间），原文件以软链接引用，仅复制需修改的文件");
            Shell(S, "[ -d /etc_rw ] && touch /etc_rw/.z39_rw && rm -f /etc_rw/.z39_rw && echo RW_OK", out o);
            if (o.IndexOf("RW_OK") < 0) { err = "设备 /etc_rw 不可写，无法在 squashfs 设备上安装"; return false; }
            Shell(S, "[ -d /etc_ro/web/tmpl ] && echo HAS_TMPL || true", out o);
            bool hasTmpl = o.IndexOf("HAS_TMPL") >= 0;

            // 1. back up original NV path values (keep the first backup when upgrading)
            string bak = "#!/bin/sh\n" +
                "mkdir -p /etc_rw/z39_bak\n" +
                "[ -f /etc_rw/z39_bak/path_sh.orig ] || nv get path_sh | tr -d '\\r\\n' > /etc_rw/z39_bak/path_sh.orig\n" +
                "[ -f /etc_rw/z39_bak/path_ro.orig ] || nv get path_ro | tr -d '\\r\\n' > /etc_rw/z39_bak/path_ro.orig\n" +
                "echo BAK_OK\n";
            if (!RunRemoteScript(S, "z39sqbak.sh", bak, out o) || o.IndexOf("BAK_OK") < 0) { err = "备份 NV 失败: " + o; return false; }
            Say("原 NV path_sh/path_ro 已备份 (/etc_rw/z39_bak)");

            // 2. build /etc_rw/sbin and /etc_rw/etc_ro mirror (symlinks to stock files, copies only for modified files)
            Say("正在构建 /etc_rw/sbin 与 /etc_rw/etc_ro 镜像（软链接原文件，仅复制需修改的文件）...");
            // Boot hook: unpack the blob into tmpfs and build the js/subpg/tmpl mirrors in tmpfs too.
            // The 37+ stock subpage symlinks are only needed at runtime by goahead, so keeping them in
            // /tmp (tmpfs) instead of jffs2 saves ~8KB and leaves room for the blob on 384KB devices.
            string hook = "\n# z39webd: 39-port API helper (SquashFS NV path_sh/path_ro redirection)\n" +
                "if [ ! -e /tmp/z39webd.boot.done ] && [ -f /etc_rw/z39blob.zip ]; then\n" +
                "    touch /tmp/z39webd.boot.done\n" +
                "    rm -rf /tmp/z39unpack /tmp/z39web\n" +
                "    mkdir -p /tmp/z39unpack /tmp/z39web/js /tmp/z39web/subpg /tmp/z39web/tmpl\n" +
                "    unzip -oq /etc_rw/z39blob.zip -d /tmp/z39unpack\n" +
                "    chmod 755 /tmp/z39unpack/bin/z39webd\n" +
                "    if [ -f /etc_rw/z39_bak/default_parameter_user.z39 ] && [ -e /etc_ro/default/default_parameter_user ]; then\n" +
                "        /bin/mount -o bind /etc_rw/z39_bak/default_parameter_user.z39 /etc_ro/default/default_parameter_user 2>/dev/null\n" +
                "    fi\n" +
                "    mkdir -p /etc_rw/orig_web\n" +
                "    /bin/mount -o bind /etc_ro/web /etc_rw/orig_web 2>/dev/null\n" +
                "    for f in /etc_rw/orig_web/js/*; do n=${f##*/}; ln -s \"$f\" \"/tmp/z39web/js/$n\"; done\n" +
                "    for f in /etc_rw/orig_web/subpg/*; do [ -e \"$f\" ] || continue; n=${f##*/}; ln -s \"$f\" \"/tmp/z39web/subpg/$n\"; done\n" +
                "    for f in /etc_rw/orig_web/tmpl/*; do [ -e \"$f\" ] || continue; n=${f##*/}; ln -s \"$f\" \"/tmp/z39web/tmpl/$n\"; done\n" +
                "    ln -s /tmp/z39unpack/web/hook/js/z39ext /tmp/z39web/js/z39ext\n" +
                "    ln -s /tmp/z39unpack/web/hook/subpg/z39ext /tmp/z39web/subpg/z39ext\n" +
                "    ln -s /tmp/z39unpack/web/hook/tmpl/z39ext /tmp/z39web/tmpl/z39ext\n" +
                "    cat /etc_rw/orig_web/index.html > /tmp/z39web/index.html 2>/dev/null\n" +
                "    grep -q 'z39ext/hook.js' /tmp/z39web/index.html || echo '<script src=\"js/z39ext/hook.js\"></script>' >> /tmp/z39web/index.html\n" +
                "    /bin/mount -o bind /etc_rw/etc_ro/web /etc_ro/web 2>/dev/null\n" +
                "    (sh -c 'trap \"\" HUP; /tmp/z39unpack/bin/z39webd -s /tmp/z39unpack/web/console" + optArg + " >/tmp/z39webd.log 2>&1 </dev/null &')\n" +
                "fi\n";
            string setup = "#!/bin/sh\n" +
                "umount /etc_ro/web 2>/dev/null\n" +
                "umount /etc_rw/orig_web 2>/dev/null\n" +
                "umount /etc_ro/default/default_parameter_user 2>/dev/null\n" +
                "if [ -f /etc_ro/default/default_parameter_user ]; then\n" +
                "    cp /etc_ro/default/default_parameter_user /etc_rw/z39_bak/default_parameter_user.z39\n" +
                "    printf '\\n# z39web_nv_override\\npath_sh=/etc_rw/sbin/\\npath_ro=/etc_rw/etc_ro/\\n' >> /etc_rw/z39_bak/default_parameter_user.z39\n" +
                "fi\n" +
                "rm -rf /etc_rw/sbin /etc_rw/etc_ro /etc_rw/orig_web\n" +
                "mkdir -p /etc_rw/sbin /etc_rw/etc_ro/web /etc_rw/orig_web\n" +
                "chmod 755 /etc_rw/sbin /etc_rw/etc_ro /etc_rw/etc_ro/web\n" +
                "for f in /sbin/*; do n=${f##*/}; case \"$n\" in global.sh|rm_dev.sh) ;; *) ln -s \"$f\" \"/etc_rw/sbin/$n\" ;; esac; done\n" +
                "cp /sbin/rm_dev.sh /etc_rw/sbin/rm_dev.sh\n" +
                "cat >> /etc_rw/sbin/rm_dev.sh <<'HOOK_EOF'\n" + hook + "HOOK_EOF\n" +
                "cp /sbin/global.sh /etc_rw/sbin/global.sh\n" +
                "cat >> /etc_rw/sbin/global.sh <<'HOOK_EOF'\n" + hook + "HOOK_EOF\n" +
                "chmod 755 /etc_rw/sbin/rm_dev.sh /etc_rw/sbin/global.sh\n" +
                "for f in /etc_ro/*; do n=${f##*/}; [ \"$n\" = \"web\" ] && continue; ln -s \"$f\" \"/etc_rw/etc_ro/$n\"; done\n" +
                "for f in /etc_ro/web/*; do n=${f##*/}; case \"$n\" in index.html|js|subpg|tmpl) ;; *) ln -s \"/etc_rw/orig_web/$n\" \"/etc_rw/etc_ro/web/$n\" ;; esac; done\n" +
                "rm -rf /etc_rw/etc_ro/web/js /etc_rw/etc_ro/web/subpg /etc_rw/etc_ro/web/tmpl /etc_rw/etc_ro/web/index.html\n" +
                "ln -s /tmp/z39web/js /etc_rw/etc_ro/web/js\n" +
                "ln -s /tmp/z39web/subpg /etc_rw/etc_ro/web/subpg\n" +
                "ln -s /tmp/z39web/tmpl /etc_rw/etc_ro/web/tmpl\n" +
                "ln -s /tmp/z39web/index.html /etc_rw/etc_ro/web/index.html\n" +
                "echo SETUP_OK\n";
            if (!RunRemoteScript(S, "z39sqsetup.sh", setup, out o) || o.IndexOf("SETUP_OK") < 0) { err = "构建 SquashFS 重定向目录失败: " + o; return false; }
            Say("重定向目录镜像已建立（软链接回原 /sbin 与 /etc_ro 文件）");

            // 3. push the single-file compressed payload blob (contains z39webd + web hook + console).
            //    It is prebuilt by installer/build.sh with the bundled 7-Zip (tools/7z/7z.exe); when
            //    payload/z39blob*.zip is missing the installer rebuilds it on the fly through the
            //    bundled 7z.exe fallback (no modern .NET runtime required, keeps Windows 7 support).
            //    The 384KB jffs2 userdata partition cannot hold 20+ separate files (inode overhead +
            //    fragmentation fills it before the per-file writes finish), but a single ~184KB
            //    compressed blob fits; the boot hook unpacks it into /tmp (tmpfs) at startup.
            string blobName = hasTmpl ? "z39blob_tmpl.zip" : "z39blob.zip";
            string blobLocal = Path.Combine(payload, blobName);
            bool blobIsTemp = false;
            if (!File.Exists(blobLocal))
            {
                Say("未找到预构建压缩包 payload/" + blobName + "，改用外挂 7z.exe 现场打包...");
                if (!PackBlob7z(payload, hasTmpl, out blobLocal, out err)) { return false; }
                blobIsTemp = true;
                Say("已用 7z.exe 打包整包压缩包（" + new FileInfo(blobLocal).Length + " 字节）");
            }
            try
            {
                Say("正在推送整包压缩包 (" + Path.GetFileName(blobLocal) + "，" + new FileInfo(blobLocal).Length + " 字节)...");
                if (!Push(S, blobLocal, "/etc_rw/z39blob.zip", out o)) { err = "推送整包压缩包失败: " + o; return false; }
                Say("整包压缩包已推送 (/etc_rw/z39blob.zip)");
                Shell(S, "if [ -e /etc_rw/sbin/z39webd ]; then rm -f /etc_rw/sbin/z39webd; echo Z39_OLD_BIN_CLEANED; fi", out o);
                if (o.IndexOf("Z39_OLD_BIN_CLEANED") >= 0) { Say("已清理旧版逐文件安装残留 (/etc_rw/sbin/z39webd)"); }
                Shell(S, "if [ -f /etc_rw/sbin/terminal_mgmt ]; then rm -f /etc_rw/sbin/terminal_mgmt; echo Z39_TMWRAP_CLEANED; fi", out o);
                if (o.IndexOf("Z39_TMWRAP_CLEANED") >= 0) { Say("已移除旧版 terminal_mgmt 包装脚本（保留设备自带 /bin/terminal_mgmt）"); }
            }
            finally
            {
                if (blobIsTemp) { try { File.Delete(blobLocal); } catch { } }
            }

            // index.html is generated in tmpfs at boot/start from the stock squashfs copy + hook tag
            // (symlinked as /etc_rw/etc_ro/web/index.html), so no jffs2 write is needed here.

            // 6. apply NV path redirection (persisted across reboots with nv save)
            Say("正在设置 NV 重定向路径（path_sh/path_ro）...");
            Shell(S, "nv set path_sh=/etc_rw/sbin/; nv set path_ro=/etc_rw/etc_ro/; nv save", out o, 20000);
            Shell(S, "nv get path_sh; nv get path_ro", out o);
            if (o.IndexOf("/etc_rw/sbin") < 0 || o.IndexOf("/etc_rw/etc_ro") < 0)
            {
                err = "设置 NV path_sh/path_ro 失败: " + o;
                return false;
            }
            Say("NV 已设置并保存: path_sh=/etc_rw/sbin/  path_ro=/etc_rw/etc_ro/");

            // 7. bind-mount redirected web and start z39webd now
            Say("正在重定向原版 Web 目录并启动 z39webd...");
            string startSh = "#!/bin/sh\n" +
                "touch /tmp/z39webd.boot.done\n" +
                "pkill z39webd 2>/dev/null\n" +
                "killall z39webd 2>/dev/null\n" +
                "sleep 1\n" +
                "rm -rf /tmp/z39unpack /tmp/z39web\n" +
                "mkdir -p /tmp/z39unpack /tmp/z39web/js /tmp/z39web/subpg /tmp/z39web/tmpl\n" +
                "unzip -oq /etc_rw/z39blob.zip -d /tmp/z39unpack\n" +
                "chmod 755 /tmp/z39unpack/bin/z39webd\n" +
                "umount /etc_ro/web 2>/dev/null\n" +
                "umount /etc_rw/orig_web 2>/dev/null\n" +
                "umount /etc_ro/default/default_parameter_user 2>/dev/null\n" +
                "if [ -f /etc_rw/z39_bak/default_parameter_user.z39 ] && [ -e /etc_ro/default/default_parameter_user ]; then mount -o bind /etc_rw/z39_bak/default_parameter_user.z39 /etc_ro/default/default_parameter_user; fi\n" +
                "rm -f /tmp/z39webd.lock /tmp/z39webd.log /tmp/terminal_mgmt.log /tmp/terminal_mgmt.time\n" +
                "mount -o bind /etc_ro/web /etc_rw/orig_web\n" +
                "for f in /etc_rw/orig_web/js/*; do n=${f##*/}; ln -s \"$f\" \"/tmp/z39web/js/$n\"; done\n" +
                "for f in /etc_rw/orig_web/subpg/*; do [ -e \"$f\" ] || continue; n=${f##*/}; ln -s \"$f\" \"/tmp/z39web/subpg/$n\"; done\n" +
                "for f in /etc_rw/orig_web/tmpl/*; do [ -e \"$f\" ] || continue; n=${f##*/}; ln -s \"$f\" \"/tmp/z39web/tmpl/$n\"; done\n" +
                "ln -s /tmp/z39unpack/web/hook/js/z39ext /tmp/z39web/js/z39ext\n" +
                "ln -s /tmp/z39unpack/web/hook/subpg/z39ext /tmp/z39web/subpg/z39ext\n" +
                "ln -s /tmp/z39unpack/web/hook/tmpl/z39ext /tmp/z39web/tmpl/z39ext\n" +
                "cat /etc_rw/orig_web/index.html > /tmp/z39web/index.html 2>/dev/null\n" +
                "grep -q 'z39ext/hook.js' /tmp/z39web/index.html || echo '<script src=\"js/z39ext/hook.js\"></script>' >> /tmp/z39web/index.html\n" +
                "mount -o bind /etc_rw/etc_ro/web /etc_ro/web\n" +
                "(sh -c 'trap \"\" HUP; /tmp/z39unpack/bin/z39webd -s /tmp/z39unpack/web/console" + optArg + " >/tmp/z39webd.log 2>&1 </dev/null &')\n" +
                "sync\n" +
                "sleep 1\n" +
                "echo STARTED\n";
            if (!RunRemoteScript(S, "z39sqstart.sh", startSh, out o) || o.IndexOf("STARTED") < 0) { err = "启动 z39webd 失败: " + o; return false; }
            Shell(S, "ps | grep z39webd | grep -v grep", out o);
            if (o.IndexOf("z39webd") < 0)
            {
                err = "z39webd 未启动：" + o;
                return false;
            }
            Say("z39webd 已启动");

            // 8. verify API, console root and redirected stock web hook
            string api = HttpViaForward(S, 39, "/auth/status", out o);
            if (api == null || api.IndexOf("zx297520_39_webd") < 0)
            {
                err = "接口校验失败: " + (api == null ? o : api);
                return false;
            }
            Say("接口校验通过: " + api.Trim());
            string consoleRoot = HttpViaForward(S, 39, "/", out o);
            if (consoleRoot == null || consoleRoot.IndexOf("ZX297520") < 0)
            {
                err = "控制台首页校验失败（http://设备:39/ 未返回 ZX297520 控制台）";
                return false;
            }
            Say("控制台首页校验通过 (http://<设备>:39/)");
            string hookPage = HttpViaForward(S, 80, "/index.html", out o);
            if (hookPage == null || hookPage.IndexOf("js/z39ext/hook.js") < 0)
            {
                err = "原版 Web 重定向校验失败（端口 80 首页未包含 hook.js）: " + (hookPage == null ? o : "");
                return false;
            }
            string hookJs = HttpViaForward(S, 80, "/js/z39ext/hook.js", out o);
            if (hookJs == null || hookJs.IndexOf("Z39EXT") < 0)
            {
                err = "原版 Web 外挂校验失败（http://<设备>/js/z39ext/hook.js 不可访问）";
                return false;
            }
            Say("原版 Web 外挂校验通过 (http://<设备>/index.html 与 js/z39ext/hook.js)");
            Shell(S, "grep -q z39web_nv_override /etc_ro/default/default_parameter_user 2>/dev/null && echo OVERRIDE_ACTIVE || true", out o);
            if (o.IndexOf("OVERRIDE_ACTIVE") >= 0) { Say("恢复出厂固化已启用（default_parameter_user 覆盖 bind 挂载，恢复出厂后保留 path_sh/path_ro）"); }
            Shell(S, "sync", out o);
            Say("SquashFS 安装完成（重启后由 path_sh 下的启动脚本自动重新挂载并启动 z39webd）");
            return true;
        }

        public bool UninstallSquashFs(out string err)
        {
            err = "";
            string S = Dev.Serial;
            string o;
            Say("正在卸载 SquashFS 重定向安装并恢复原版状态...");
            string sh = "#!/bin/sh\n" +
                "umount /etc_ro/web 2>/dev/null\n" +
                "umount /etc_rw/orig_web 2>/dev/null\n" +
                "umount /etc_ro/default/default_parameter_user 2>/dev/null\n" +
                "pkill z39webd 2>/dev/null\n" +
                "killall z39webd 2>/dev/null\n" +
                "killall terminal_mgmt 2>/dev/null\n" +
                "sleep 1\n" +
                "rm -f /tmp/z39webd.log /tmp/z39webd.lock /tmp/z39webd.boot.done /tmp/terminal_mgmt.log /tmp/terminal_mgmt.time\n" +
                "rm -rf /tmp/z39unpack /tmp/z39web /tmp/z39stage_*\n" +
                "psh=/sbin; pro=/etc_ro\n" +
                "if [ -f /etc_rw/z39_bak/path_sh.orig ]; then psh=$(cat /etc_rw/z39_bak/path_sh.orig | tr -d '\\r\\n'); fi\n" +
                "if [ -f /etc_rw/z39_bak/path_ro.orig ]; then pro=$(cat /etc_rw/z39_bak/path_ro.orig | tr -d '\\r\\n'); fi\n" +
                "if [ -z \"$psh\" ]; then psh=/sbin; fi\n" +
                "if [ -z \"$pro\" ]; then pro=/etc_ro; fi\n" +
                "nv set path_sh=$psh\n" +
                "nv set path_ro=$pro\n" +
                "nv save\n" +
                "rm -f /etc_rw/z39blob.zip /etc_rw/ota.sh /etc_rw/ota.sh.tmp /etc_rw/z39_update.conf\n" +
                "rm -rf /etc_rw/sbin /etc_rw/etc_ro /etc_rw/orig_web /etc_rw/z39_bak\n" +
                "rm -f /tmp/z39_update.state /tmp/z39_update.lock /tmp/z39_ota.log /tmp/z39_ota.result /tmp/z39_upd.dl\n" +
                "sync\n" +
                "echo UNINSTALLED\n";
            if (!RunRemoteScript(S, "z39squninst.sh", sh, out o) || o.IndexOf("UNINSTALLED") < 0) { err = "卸载失败: " + o; return false; }
            Say("已卸载 SquashFS 安装：取消挂载、恢复 NV path_sh/path_ro 并清理 /etc_rw 重定向目录（原 squashfs 文件未改动）");
            return true;
        }

        public bool RunRemoteScript(string serial, string name, string content, out string output)
        {
            string tmp = Path.Combine(Path.GetTempPath(), "z39sh_" + DateTime.Now.Ticks.ToString());
            Directory.CreateDirectory(tmp);
            string local = Path.Combine(tmp, name);
            try
            {
                File.WriteAllBytes(local, Encoding.ASCII.GetBytes(content));
                string pushErr;
                if (!Push(serial, local, "/tmp/" + name, out pushErr)) { output = pushErr; return false; }
                Shell(serial, "sh /tmp/" + name, out output, 40000);
                string rmOut;
                Shell(serial, "rm -f /tmp/" + name, out rmOut, 8000);
                return true;
            }
            finally
            {
                try { Directory.Delete(tmp, true); } catch { }
            }
        }

        public bool Push(string serial, string local, string remote, out string output)
        {
            // Stage to /tmp (tmpfs) first, then move to the final destination on-device.
            // Direct adb push onto the small jffs2 userdata partition can stall in the
            // sync handshake while jffs2 GC runs (observed as "1 file pushed" + [timeout]
            // on low-space devices). Staging in RAM avoids the GC-sensitive adb write path;
            // the device-side mv (cp+unlink across filesystems) is not bound by adb's timeout.
            string stage = "/tmp/z39stage_" + DateTime.Now.Ticks.ToString() + "_" + Path.GetFileName(remote);
            int rc = Adb("-s " + serial + " push \"" + local + "\" " + stage, out output, 60000);
            if (rc != 0) return false;
            // adb shell always exits 0 even when the remote command fails, so verify
            // the landing via md5sum (device busybox supports md5sum) against the local
            // file hash. This catches truncated writes on nearly-full jffs2 partitions
            // where mv/cp reports success but silently writes fewer bytes.
            string localMd5 = "";
            try
            {
                using (MD5 md5 = MD5.Create())
                using (FileStream fs = File.OpenRead(local))
                {
                    byte[] hash = md5.ComputeHash(fs);
                    StringBuilder sb = new StringBuilder();
                    foreach (byte b in hash) sb.Append(b.ToString("x2"));
                    localMd5 = sb.ToString();
                }
            }
            catch { }
            Shell(serial, "mv -f " + stage + " " + remote + " 2>&1; md5sum " + remote + " 2>&1", out output, 60000);
            if (localMd5.Length > 0 && output.IndexOf(localMd5, StringComparison.OrdinalIgnoreCase) < 0)
            {
                string rmOut;
                Shell(serial, "rm -f " + stage, out rmOut, 8000);
                output = "落地校验失败(md5不匹配): " + output.Trim();
                return false;
            }
            return true;
        }

        public bool Pull(string serial, string remote, string local, out string output)
        {
            return Adb("-s " + serial + " pull " + remote + " \"" + local + "\"", out output, 30000) == 0;
        }

        public string HttpViaForward(string serial, int devicePort, string path, out string err)
        {
            err = "";
            int lp = devicePort + 39000; // 39039 / 39080
            string o;
            Adb("-s " + serial + " forward tcp:" + lp + " tcp:" + devicePort, out o, 8000);
            try
            {
                HttpWebRequest req = (HttpWebRequest)WebRequest.Create("http://127.0.0.1:" + lp + path);
                req.Timeout = 5000;
                req.ReadWriteTimeout = 5000;
                using (WebResponse resp = req.GetResponse())
                using (StreamReader sr = new StreamReader(resp.GetResponseStream(), Encoding.UTF8))
                {
                    return sr.ReadToEnd();
                }
            }
            catch (Exception ex)
            {
                err = ex.Message;
                return null;
            }
            finally
            {
                Adb("-s " + serial + " forward --remove tcp:" + lp, out o, 5000);
            }
        }
    }

    public class ModernButton : Control
    {
        public bool Primary = false;
        bool hover = false;
        bool down = false;

        public ModernButton()
        {
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw | ControlStyles.SupportsTransparentBackColor, true);
            TabStop = true;
            Cursor = Cursors.Hand;
            Font = new Font("Microsoft YaHei", 9.5f);
            BackColor = Color.Transparent;
        }

        protected override void OnMouseEnter(EventArgs e) { hover = true; Invalidate(); base.OnMouseEnter(e); }
        protected override void OnMouseLeave(EventArgs e) { hover = false; down = false; Invalidate(); base.OnMouseLeave(e); }
        protected override void OnMouseDown(MouseEventArgs e) { if (e.Button == MouseButtons.Left) { down = true; Focus(); Invalidate(); } base.OnMouseDown(e); }
        protected override void OnMouseUp(MouseEventArgs e) { if (e.Button == MouseButtons.Left) { down = false; Invalidate(); } base.OnMouseUp(e); }
        protected override void OnEnabledChanged(EventArgs e) { hover = false; down = false; Invalidate(); base.OnEnabledChanged(e); }
        protected override void OnKeyDown(KeyEventArgs e)
        {
            if (e.KeyCode == Keys.Enter || e.KeyCode == Keys.Space) { OnClick(EventArgs.Empty); e.Handled = true; }
            base.OnKeyDown(e);
        }

        static GraphicsPath RoundRect(Rectangle r, int radius)
        {
            GraphicsPath p = new GraphicsPath();
            int d = radius * 2;
            p.AddArc(r.X, r.Y, d, d, 180, 90);
            p.AddArc(r.Right - d - 1, r.Y, d, d, 270, 90);
            p.AddArc(r.Right - d - 1, r.Bottom - d - 1, d, d, 0, 90);
            p.AddArc(r.X, r.Bottom - d - 1, d, d, 90, 90);
            p.CloseFigure();
            return p;
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            Rectangle r = new Rectangle(0, 0, Width - 1, Height - 1);
            Color bg, border, fg;
            if (Primary)
            {
                if (!Enabled) { bg = Color.FromArgb(191, 226, 222); border = Color.FromArgb(191, 226, 222); fg = Color.White; }
                else
                {
                    bg = down ? Color.FromArgb(47, 162, 153) : (hover ? Color.FromArgb(52, 183, 174) : Color.FromArgb(57, 197, 187));
                    border = Color.FromArgb(47, 162, 153);
                    fg = Color.White;
                }
            }
            else
            {
                if (!Enabled) { bg = Color.FromArgb(247, 250, 250); border = Color.FromArgb(222, 236, 234); fg = Color.FromArgb(168, 196, 192); }
                else
                {
                    bg = down ? Color.FromArgb(231, 248, 247) : (hover ? Color.FromArgb(245, 251, 251) : Color.White);
                    border = Color.FromArgb(188, 220, 216);
                    fg = Color.FromArgb(35, 122, 116);
                }
            }
            using (GraphicsPath path = RoundRect(r, 4))
            {
                using (SolidBrush b = new SolidBrush(bg)) { g.FillPath(b, path); }
                using (Pen pen = new Pen(border, 1f)) { g.DrawPath(pen, path); }
            }
            TextRenderer.DrawText(g, Text, Font, r, fg, TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis);
        }
    }

    public class BrandPanel : Panel
    {
        public string GreetLead = "未连接";
        public string GreetHighlight = "";
        public string SubText = "等待连接设备";
        public string SmallText = "ZX297520 · -- · --";
        public string MetaLine = "ZX297520 控制台 · z39webd 1.0.3";
        public string VersionLine = "安装器";
        public string UpdateLine = "";

        public BrandPanel()
        {
            DoubleBuffered = true;
            ResizeRedraw = true;
            BackColor = Color.FromArgb(18, 63, 60);
        }

        public void RefreshText() { Invalidate(); }

        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.ClearTypeGridFit;
            int w = Width, h = Height;
            using (LinearGradientBrush bg = new LinearGradientBrush(new Rectangle(0, 0, w, h), Color.FromArgb(18, 63, 60), Color.FromArgb(44, 154, 146), 160f))
            {
                ColorBlend cb = new ColorBlend(3);
                cb.Colors = new Color[] { Color.FromArgb(18, 63, 60), Color.FromArgb(29, 99, 94), Color.FromArgb(44, 154, 146) };
                cb.Positions = new float[] { 0f, 0.42f, 1f };
                bg.InterpolationColors = cb;
                g.FillRectangle(bg, 0, 0, w, h);
            }
            using (Pen sp = new Pen(Color.FromArgb(30, 57, 197, 187), 2f))
            {
                for (int x = -h; x < w + h; x += 16) { g.DrawLine(sp, x, 0, x + h, h); }
            }
            int padX = 28;
            using (Font fBrand = new Font("Microsoft YaHei", 18f, FontStyle.Bold))
            using (Font fSub = new Font("Microsoft YaHei", 8.5f))
            using (Font fGreet = new Font("Microsoft YaHei", 14f))
            using (Font fGreetB = new Font("Microsoft YaHei", 14f, FontStyle.Bold))
            using (Font fSub2 = new Font("Microsoft YaHei", 9f))
            using (Font fSmall = new Font("Microsoft YaHei", 8.5f))
            using (SolidBrush white = new SolidBrush(Color.White))
            using (SolidBrush dim = new SolidBrush(Color.FromArgb(140, 255, 255, 255)))
            using (SolidBrush dim2 = new SolidBrush(Color.FromArgb(188, 255, 255, 255)))
            using (SolidBrush dim3 = new SolidBrush(Color.FromArgb(132, 255, 255, 255)))
            using (SolidBrush pale = new SolidBrush(Color.FromArgb(233, 251, 249)))
            using (SolidBrush high = new SolidBrush(Color.FromArgb(136, 220, 214)))
            {
                g.DrawString("ZX297520", fBrand, white, padX - 3, 22);
                g.DrawString("WEB EXTENSION INSTALLER", fSub, dim, padX, 61);
                int cy = h * 46 / 100;
                int barTop = cy - 44;
                using (SolidBrush barB = new SolidBrush(Color.FromArgb(191, 57, 197, 187))) { g.FillRectangle(barB, padX, barTop, 2, 96); }
                int tx = padX + 15;
                int tw = w - tx - 20;
                int y = barTop - 2;
                g.DrawString(GreetLead, fGreet, pale, tx, y);
                if (GreetHighlight.Length > 0)
                {
                    SizeF sz = g.MeasureString(GreetLead, fGreet);
                    g.DrawString(GreetHighlight, fGreetB, high, tx + sz.Width - 3, y);
                }
                y += 34;
                SizeF subSz = g.MeasureString(SubText, fSub2, Math.Max(80, tw));
                g.DrawString(SubText, fSub2, dim2, new RectangleF(tx, y, tw, Math.Max(26, subSz.Height + 8)));
                y += Math.Max(20, (int)Math.Ceiling(subSz.Height)) + 10;
                g.DrawString(SmallText, fSmall, dim3, tx, y);
                float my = h - 60;
                if (UpdateLine.Length > 0) { my -= 19; }
                g.DrawString(MetaLine, fSmall, dim3, padX, my);
                g.DrawString(VersionLine, fSmall, dim3, padX, my + 19);
                if (UpdateLine.Length > 0) { g.DrawString(UpdateLine, fSmall, high, padX, my + 38); }
            }
        }
    }

    public class DeviceChoice : Control
    {
        public string TitleText = "";
        public string Serial = "";
        public bool UnknownImei = false;
        public bool Checked = false;
        bool hover = false;

        public DeviceChoice()
        {
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw | ControlStyles.SupportsTransparentBackColor, true);
            BackColor = Color.White;
            Cursor = Cursors.Hand;
            TabStop = true;
        }

        protected override void OnMouseEnter(EventArgs e) { hover = true; Invalidate(); base.OnMouseEnter(e); }
        protected override void OnMouseLeave(EventArgs e) { hover = false; Invalidate(); base.OnMouseLeave(e); }
        protected override void OnKeyDown(KeyEventArgs e)
        {
            if (e.KeyCode == Keys.Space || e.KeyCode == Keys.Enter) { OnClick(EventArgs.Empty); e.Handled = true; }
            base.OnKeyDown(e);
        }

        static GraphicsPath RoundRect(Rectangle r, int radius)
        {
            GraphicsPath p = new GraphicsPath();
            int d = radius * 2;
            p.AddArc(r.X, r.Y, d, d, 180, 90);
            p.AddArc(r.Right - d - 1, r.Y, d, d, 270, 90);
            p.AddArc(r.Right - d - 1, r.Bottom - d - 1, d, d, 0, 90);
            p.AddArc(r.X, r.Bottom - d - 1, d, d, 90, 90);
            p.CloseFigure();
            return p;
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.ClearTypeGridFit;
            Rectangle r = new Rectangle(0, 0, Width - 1, Height - 1);
            Color bg = Checked ? Color.FromArgb(231, 248, 247) : (hover ? Color.FromArgb(246, 251, 251) : Color.White);
            Color bd = Checked ? Color.FromArgb(57, 197, 187) : Color.FromArgb(214, 228, 226);
            using (GraphicsPath p = RoundRect(r, 6))
            {
                using (SolidBrush b = new SolidBrush(bg)) { g.FillPath(b, p); }
                using (Pen pen = new Pen(bd, 1f)) { g.DrawPath(pen, p); }
            }
            Rectangle cr = new Rectangle(14, Height / 2 - 8, 16, 16);
            using (Pen pen = new Pen(Checked ? Color.FromArgb(57, 197, 187) : Color.FromArgb(154, 179, 176), 1.6f)) { g.DrawEllipse(pen, cr); }
            if (Checked)
            {
                using (SolidBrush b = new SolidBrush(Color.FromArgb(57, 197, 187))) { g.FillEllipse(b, cr.X + 4, cr.Y + 4, 8, 8); }
            }
            using (Font f1 = new Font("Microsoft YaHei", 10f, FontStyle.Bold))
            using (Font f2 = new Font("Microsoft YaHei", 9f))
            using (SolidBrush b1 = new SolidBrush(UnknownImei ? Color.FromArgb(176, 106, 27) : Color.FromArgb(27, 95, 90)))
            using (SolidBrush b2 = new SolidBrush(Color.FromArgb(122, 157, 153)))
            {
                float x = 40;
                float y = (Height - 22) / 2f;
                g.DrawString(TitleText, f1, b1, x, y);
                float tw = g.MeasureString(TitleText, f1).Width;
                g.DrawString("  ·  " + Serial, f2, b2, x + tw, y + 2);
            }
        }
    }

    public class DeviceSelectDialog : Form
    {
        public AdbDevice Selected = null;
        public bool WirelessRequested = false;
        List<AdbDevice> devices;
        List<DeviceChoice> rows = new List<DeviceChoice>();
        int selectedIndex = 0;

        public DeviceSelectDialog(List<AdbDevice> devs)
        {
            devices = devs;
            this.Text = "选择设备";
            this.FormBorderStyle = FormBorderStyle.FixedDialog;
            this.MaximizeBox = false;
            this.MinimizeBox = false;
            this.ShowInTaskbar = false;
            this.StartPosition = FormStartPosition.CenterParent;
            this.BackColor = Color.White;
            this.Font = new Font("Microsoft YaHei", 9f);
            this.DoubleBuffered = true;
            this.KeyPreview = true;
            int W = 500;
            int n = devs.Count;
            int listTop = 84;
            int fullH = n * 50 - 8;
            int listH = fullH > 248 ? 248 : fullH;
            int clientH = listTop + listH + 18 + 36 + 22;
            this.ClientSize = new Size(W, clientH);

            Label head = new Label();
            head.Text = "当前已连接" + n + "台设备，请选择需要连接的设备";
            head.Font = new Font("Microsoft YaHei", 12.5f, FontStyle.Bold);
            head.ForeColor = Color.FromArgb(27, 95, 90);
            head.AutoSize = false;
            head.Bounds = new Rectangle(24, 20, W - 48, 30);
            this.Controls.Add(head);

            Label tip = new Label();
            tip.Text = "设备标识来自 nv get imei";
            tip.Font = new Font("Microsoft YaHei", 9f);
            tip.ForeColor = Color.FromArgb(122, 157, 153);
            tip.AutoSize = true;
            tip.Location = new Point(24, 54);
            this.Controls.Add(tip);

            Panel listWrap = new Panel();
            listWrap.Location = new Point(24, listTop);
            listWrap.Size = new Size(W - 48, listH);
            listWrap.BackColor = Color.White;
            listWrap.AutoScroll = fullH > 248;
            this.Controls.Add(listWrap);

            int rowW = (fullH > 248) ? (W - 48 - 22) : (W - 48 - 6);
            for (int i = 0; i < n; i++)
            {
                int idx = i;
                DeviceChoice row = new DeviceChoice();
                row.Serial = devs[i].Serial;
                if (devs[i].Imei.Length > 0) { row.TitleText = devs[i].Imei; row.UnknownImei = false; }
                else { row.TitleText = "未知 IMEI"; row.UnknownImei = true; }
                row.Bounds = new Rectangle(0, i * 50, rowW, 42);
                row.Checked = (i == 0);
                row.Click += delegate(object s, EventArgs e) { SelectRow(idx); };
                row.DoubleClick += delegate(object s, EventArgs e) { SelectRow(idx); Accept(); };
                listWrap.Controls.Add(row);
                rows.Add(row);
            }

            ModernButton btnCancel = new ModernButton();
            btnCancel.Text = "取消";
            btnCancel.Bounds = new Rectangle(W - 24 - 84, clientH - 22 - 36, 84, 36);
            btnCancel.Click += delegate(object s, EventArgs e) { this.DialogResult = DialogResult.Cancel; };
            this.Controls.Add(btnCancel);

            ModernButton btnOk = new ModernButton();
            btnOk.Text = "连接";
            btnOk.Primary = true;
            btnOk.Bounds = new Rectangle(W - 24 - 84 - 10 - 90, clientH - 22 - 36, 90, 36);
            btnOk.Click += delegate(object s, EventArgs e) { Accept(); };
            this.Controls.Add(btnOk);

            ModernButton btnWireless = new ModernButton();
            btnWireless.Text = "连接到无线adb设备";
            btnWireless.Font = new Font("Microsoft YaHei", 9f);
            btnWireless.Bounds = new Rectangle(24, clientH - 22 - 36, 172, 36);
            btnWireless.Click += delegate(object s, EventArgs e)
            {
                this.WirelessRequested = true;
                this.DialogResult = DialogResult.Retry;
            };
            this.Controls.Add(btnWireless);
        }

        void SelectRow(int idx)
        {
            selectedIndex = idx;
            for (int i = 0; i < rows.Count; i++)
            {
                rows[i].Checked = (i == idx);
                rows[i].Invalidate();
            }
        }

        void Accept()
        {
            if (selectedIndex < 0 || selectedIndex >= devices.Count) { return; }
            AdbDevice d = new AdbDevice();
            d.Serial = devices[selectedIndex].Serial;
            d.Imei = devices[selectedIndex].Imei;
            Selected = d;
            this.DialogResult = DialogResult.OK;
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            base.OnPaint(e);
            using (SolidBrush b = new SolidBrush(Color.FromArgb(57, 197, 187))) { e.Graphics.FillRectangle(b, 0, 0, Width, 4); }
        }

        protected override void OnKeyDown(KeyEventArgs e)
        {
            if (e.KeyCode == Keys.Escape) { this.DialogResult = DialogResult.Cancel; e.Handled = true; }
            else if (e.KeyCode == Keys.Enter) { Accept(); e.Handled = true; }
            base.OnKeyDown(e);
        }
    }

    public class WirelessSelectDialog : Form
    {
        public string Selected = null;
        List<string> items;
        List<DeviceChoice> rows = new List<DeviceChoice>();
        int selectedIndex = 0;

        public WirelessSelectDialog(List<string> candidates)
        {
            items = candidates;
            this.Text = "选择无线 ADB 设备";
            this.FormBorderStyle = FormBorderStyle.FixedDialog;
            this.MaximizeBox = false;
            this.MinimizeBox = false;
            this.ShowInTaskbar = false;
            this.StartPosition = FormStartPosition.CenterParent;
            this.BackColor = Color.White;
            this.Font = new Font("Microsoft YaHei", 9f);
            this.DoubleBuffered = true;
            this.KeyPreview = true;
            int W = 500;
            int n = candidates.Count;
            int listTop = 84;
            int fullH = n * 50 - 8;
            int listH = fullH > 248 ? 248 : fullH;
            int clientH = listTop + listH + 18 + 36 + 22;
            this.ClientSize = new Size(W, clientH);

            Label head = new Label();
            head.Text = "发现" + n + "个开放的无线 ADB 端口，请选择要连接的设备";
            head.Font = new Font("Microsoft YaHei", 12.5f, FontStyle.Bold);
            head.ForeColor = Color.FromArgb(27, 95, 90);
            head.AutoSize = false;
            head.Bounds = new Rectangle(24, 20, W - 48, 30);
            this.Controls.Add(head);

            Label tip = new Label();
            tip.Text = "将执行 adb connect <地址> 连接所选无线 ADB 设备";
            tip.Font = new Font("Microsoft YaHei", 9f);
            tip.ForeColor = Color.FromArgb(122, 157, 153);
            tip.AutoSize = true;
            tip.Location = new Point(24, 54);
            this.Controls.Add(tip);

            Panel listWrap = new Panel();
            listWrap.Location = new Point(24, listTop);
            listWrap.Size = new Size(W - 48, listH);
            listWrap.BackColor = Color.White;
            listWrap.AutoScroll = fullH > 248;
            this.Controls.Add(listWrap);

            int rowW = (fullH > 248) ? (W - 48 - 22) : (W - 48 - 6);
            for (int i = 0; i < n; i++)
            {
                int idx = i;
                DeviceChoice row = new DeviceChoice();
                row.TitleText = candidates[i];
                row.Serial = "无线 ADB 端口 5555 已开放";
                row.UnknownImei = false;
                row.Bounds = new Rectangle(0, i * 50, rowW, 42);
                row.Checked = (i == 0);
                row.Click += delegate(object s, EventArgs e) { SelectRow(idx); };
                row.DoubleClick += delegate(object s, EventArgs e) { SelectRow(idx); Accept(); };
                listWrap.Controls.Add(row);
                rows.Add(row);
            }

            ModernButton btnCancel = new ModernButton();
            btnCancel.Text = "取消";
            btnCancel.Bounds = new Rectangle(W - 24 - 84, clientH - 22 - 36, 84, 36);
            btnCancel.Click += delegate(object s, EventArgs e) { this.DialogResult = DialogResult.Cancel; };
            this.Controls.Add(btnCancel);

            ModernButton btnOk = new ModernButton();
            btnOk.Text = "连接";
            btnOk.Primary = true;
            btnOk.Bounds = new Rectangle(W - 24 - 84 - 10 - 90, clientH - 22 - 36, 90, 36);
            btnOk.Click += delegate(object s, EventArgs e) { Accept(); };
            this.Controls.Add(btnOk);
        }

        void SelectRow(int idx)
        {
            selectedIndex = idx;
            for (int i = 0; i < rows.Count; i++)
            {
                rows[i].Checked = (i == idx);
                rows[i].Invalidate();
            }
        }

        void Accept()
        {
            if (selectedIndex < 0 || selectedIndex >= items.Count) { return; }
            Selected = items[selectedIndex];
            this.DialogResult = DialogResult.OK;
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            base.OnPaint(e);
            using (SolidBrush b = new SolidBrush(Color.FromArgb(57, 197, 187))) { e.Graphics.FillRectangle(b, 0, 0, Width, 4); }
        }

        protected override void OnKeyDown(KeyEventArgs e)
        {
            if (e.KeyCode == Keys.Escape) { this.DialogResult = DialogResult.Cancel; e.Handled = true; }
            else if (e.KeyCode == Keys.Enter) { Accept(); e.Handled = true; }
            base.OnKeyDown(e);
        }
    }

    public class SerialPortSelectDialog : Form
    {
        public SerialPortInfo Selected = null;
        List<SerialPortInfo> ports;
        List<DeviceChoice> rows = new List<DeviceChoice>();
        int selectedIndex = 0;

        public SerialPortSelectDialog(List<SerialPortInfo> items)
        {
            ports = items;
            this.Text = "选择 AT 串口";
            this.FormBorderStyle = FormBorderStyle.FixedDialog;
            this.MaximizeBox = false;
            this.MinimizeBox = false;
            this.ShowInTaskbar = false;
            this.StartPosition = FormStartPosition.CenterParent;
            this.BackColor = Color.White;
            this.Font = new Font("Microsoft YaHei", 9f);
            this.DoubleBuffered = true;
            this.KeyPreview = true;
            int W = 500;
            int n = items.Count;
            int listTop = 84;
            int fullH = n * 50 - 8;
            int listH = fullH > 248 ? 248 : fullH;
            int clientH = listTop + listH + 18 + 36 + 22;
            this.ClientSize = new Size(W, clientH);

            Label head = new Label();
            head.Text = "检测到" + n + "个串口，请选择设备的 AT 串口";
            head.Font = new Font("Microsoft YaHei", 12.5f, FontStyle.Bold);
            head.ForeColor = Color.FromArgb(27, 95, 90);
            head.AutoSize = false;
            head.Bounds = new Rectangle(24, 20, W - 48, 30);
            this.Controls.Add(head);

            Label tip = new Label();
            tip.Text = "用于通过 AT 后门唤醒 adbd，请选择 AT Interface 对应的 COM 口";
            tip.Font = new Font("Microsoft YaHei", 9f);
            tip.ForeColor = Color.FromArgb(122, 157, 153);
            tip.AutoSize = true;
            tip.Location = new Point(24, 54);
            this.Controls.Add(tip);

            Panel listWrap = new Panel();
            listWrap.Location = new Point(24, listTop);
            listWrap.Size = new Size(W - 48, listH);
            listWrap.BackColor = Color.White;
            listWrap.AutoScroll = fullH > 248;
            this.Controls.Add(listWrap);

            int prefer = Tools.PreferAtPortIndex(items);
            if (prefer < 0) { prefer = 0; }
            selectedIndex = prefer;
            int rowW = (fullH > 248) ? (W - 48 - 22) : (W - 48 - 6);
            for (int i = 0; i < n; i++)
            {
                int idx = i;
                DeviceChoice row = new DeviceChoice();
                row.TitleText = items[i].PortName;
                row.Serial = items[i].ExtraText();
                row.UnknownImei = false;
                row.Bounds = new Rectangle(0, i * 50, rowW, 42);
                row.Checked = (i == selectedIndex);
                row.Click += delegate(object s, EventArgs e) { SelectRow(idx); };
                row.DoubleClick += delegate(object s, EventArgs e) { SelectRow(idx); Accept(); };
                listWrap.Controls.Add(row);
                rows.Add(row);
            }

            ModernButton btnCancel = new ModernButton();
            btnCancel.Text = "取消";
            btnCancel.Bounds = new Rectangle(W - 24 - 84, clientH - 22 - 36, 84, 36);
            btnCancel.Click += delegate(object s, EventArgs e) { this.DialogResult = DialogResult.Cancel; };
            this.Controls.Add(btnCancel);

            ModernButton btnOk = new ModernButton();
            btnOk.Text = "唤醒";
            btnOk.Primary = true;
            btnOk.Bounds = new Rectangle(W - 24 - 84 - 10 - 90, clientH - 22 - 36, 90, 36);
            btnOk.Click += delegate(object s, EventArgs e) { Accept(); };
            this.Controls.Add(btnOk);
        }

        void SelectRow(int idx)
        {
            selectedIndex = idx;
            for (int i = 0; i < rows.Count; i++)
            {
                rows[i].Checked = (i == idx);
                rows[i].Invalidate();
            }
        }

        void Accept()
        {
            if (selectedIndex < 0 || selectedIndex >= ports.Count) { return; }
            SerialPortInfo p = new SerialPortInfo();
            p.PortName = ports[selectedIndex].PortName;
            p.Description = ports[selectedIndex].Description;
            p.Manufacturer = ports[selectedIndex].Manufacturer;
            Selected = p;
            this.DialogResult = DialogResult.OK;
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            base.OnPaint(e);
            using (SolidBrush b = new SolidBrush(Color.FromArgb(57, 197, 187))) { e.Graphics.FillRectangle(b, 0, 0, Width, 4); }
        }

        protected override void OnKeyDown(KeyEventArgs e)
        {
            if (e.KeyCode == Keys.Escape) { this.DialogResult = DialogResult.Cancel; e.Handled = true; }
            else if (e.KeyCode == Keys.Enter) { Accept(); e.Handled = true; }
            base.OnKeyDown(e);
        }
    }

    public class AnnouncementDialog : Form
    {
        struct MarkSeg
        {
            public int Start;
            public int Length;
            public bool Bold;
            public bool Underline;
            public bool Red;
        }

        CheckBox chkAccept;
        ModernButton btnOk;
        List<Font> markFonts = new List<Font>();

        public AnnouncementDialog()
        {
            this.Text = "公告";
            this.FormBorderStyle = FormBorderStyle.FixedDialog;
            this.MaximizeBox = false;
            this.MinimizeBox = false;
            this.ShowInTaskbar = false;
            this.StartPosition = FormStartPosition.CenterScreen;
            this.BackColor = Color.White;
            this.Font = new Font("Microsoft YaHei", 9f);
            this.KeyPreview = true;
            int W = 800;
            this.ClientSize = new Size(W, 628);

            Label title = new Label();
            title.Text = "公告";
            title.Font = new Font("Microsoft YaHei", 15f, FontStyle.Bold);
            title.ForeColor = Color.FromArgb(27, 95, 90);
            title.AutoSize = true;
            title.Location = new Point(28, 20);
            this.Controls.Add(title);

            Label sub = new Label();
            sub.Text = "使用前请仔细阅读以下免责声明与开源协议";
            sub.Font = new Font("Microsoft YaHei", 9f);
            sub.ForeColor = Color.FromArgb(122, 157, 153);
            sub.AutoSize = true;
            sub.Location = new Point(28, 56);
            this.Controls.Add(sub);

            Panel tip = new Panel();
            tip.BackColor = Color.FromArgb(253, 239, 237);
            tip.Bounds = new Rectangle(28, 82, W - 56, 66);
            tip.Paint += delegate(object s, PaintEventArgs pe)
            {
                using (Pen pen = new Pen(Color.FromArgb(238, 180, 172)))
                {
                    pe.Graphics.DrawRectangle(pen, 0, 0, tip.Width - 1, tip.Height - 1);
                }
            };
            Panel tipBar = new Panel();
            tipBar.BackColor = Color.FromArgb(192, 0, 0);
            tipBar.Bounds = new Rectangle(0, 0, 4, tip.Height);
            tip.Controls.Add(tipBar);
            Label tipText = new Label();
            tipText.AutoSize = false;
            tipText.UseMnemonic = false;
            tipText.Bounds = new Rectangle(16, 8, tip.Width - 26, tip.Height - 14);
            tipText.TextAlign = ContentAlignment.MiddleLeft;
            tipText.Font = new Font("Microsoft YaHei", 10.5f, FontStyle.Bold);
            tipText.ForeColor = Color.FromArgb(176, 24, 24);
            tipText.Text = "重要提示：本软件不会修改或自动开启设备的远控、升级、二次认证等功能。\r\n安装后若显示“已启用”，是固件本身默认开启或商家/第三方预装，并非本软件所致。";
            tip.Controls.Add(tipText);
            this.Controls.Add(tip);

            RichTextBox txt = new RichTextBox();
            txt.ReadOnly = true;
            txt.DetectUrls = false;
            txt.BorderStyle = BorderStyle.FixedSingle;
            txt.BackColor = Color.FromArgb(248, 252, 252);
            txt.ForeColor = Color.FromArgb(44, 75, 72);
            txt.Font = new Font("Microsoft YaHei", 9.8f);
            txt.WordWrap = true;
            txt.ScrollBars = RichTextBoxScrollBars.Vertical;
            txt.Bounds = new Rectangle(28, 160, W - 56, 362);
            txt.TabStop = false;
            ApplyMarkdown(txt, Tools.AnnouncementText);
            this.Controls.Add(txt);

            LinkLabel lnk = new LinkLabel();
            lnk.Text = "GNU Affero General Public License v3.0 (AGPL-3.0) · 查看完整协议";
            lnk.AutoSize = true;
            lnk.Location = new Point(28, 532);
            lnk.LinkColor = Color.FromArgb(35, 122, 116);
            lnk.ActiveLinkColor = Color.FromArgb(47, 162, 153);
            lnk.LinkBehavior = LinkBehavior.HoverUnderline;
            lnk.Click += delegate { try { Process.Start(Tools.LicenseUrl); } catch { } };
            this.Controls.Add(lnk);

            chkAccept = new CheckBox();
            chkAccept.Text = "我已阅读并接受以上内容";
            chkAccept.Font = new Font("Microsoft YaHei", 10f);
            chkAccept.ForeColor = Color.FromArgb(27, 95, 90);
            chkAccept.BackColor = Color.White;
            chkAccept.AutoSize = true;
            chkAccept.Location = new Point(28, 578);
            chkAccept.CheckedChanged += delegate { if (btnOk != null) { btnOk.Enabled = chkAccept.Checked; } };
            this.Controls.Add(chkAccept);

            btnOk = new ModernButton();
            btnOk.Text = "确认";
            btnOk.Primary = true;
            btnOk.Enabled = false;
            btnOk.Bounds = new Rectangle(W - 28 - 110, 568, 110, 38);
            btnOk.Click += delegate(object s, EventArgs e)
            {
                if (!chkAccept.Checked) { return; }
                this.DialogResult = DialogResult.OK;
                this.Close();
            };
            this.Controls.Add(btnOk);
        }

        static bool At(string s, int i, string token)
        {
            return i + token.Length <= s.Length &&
                   string.Compare(s, i, token, 0, token.Length, StringComparison.Ordinal) == 0;
        }

        void ApplyMarkdown(RichTextBox box, string src)
        {
            /* RichTextBox normalizes CRLF to LF in Text; use LF indices too. */
            src = src.Replace("\r\n", "\n").Replace('\r', '\n');
            StringBuilder plain = new StringBuilder();
            List<MarkSeg> chars = new List<MarkSeg>();
            bool bold = false, underline = false, red = false;
            int i = 0;
            while (i < src.Length)
            {
                if (At(src, i, "**")) { bold = !bold; i += 2; continue; }
                if (At(src, i, "__")) { underline = !underline; i += 2; continue; }
                if (At(src, i, "!!")) { red = !red; i += 2; continue; }
                if (At(src, i, "<u>")) { underline = true; i += 3; continue; }
                if (At(src, i, "</u>")) { underline = false; i += 4; continue; }
                if (At(src, i, "<red>")) { red = true; i += 5; continue; }
                if (At(src, i, "</red>")) { red = false; i += 6; continue; }
                MarkSeg one = new MarkSeg();
                one.Start = plain.Length;
                one.Length = 1;
                one.Bold = bold;
                one.Underline = underline;
                one.Red = red;
                chars.Add(one);
                plain.Append(src[i]);
                i++;
            }
            List<MarkSeg> segs = new List<MarkSeg>();
            for (int k = 0; k < chars.Count; k++)
            {
                MarkSeg cur = chars[k];
                if (segs.Count > 0)
                {
                    MarkSeg last = segs[segs.Count - 1];
                    if (last.Bold == cur.Bold && last.Underline == cur.Underline && last.Red == cur.Red)
                    {
                        last.Length++;
                        segs[segs.Count - 1] = last;
                        continue;
                    }
                }
                segs.Add(cur);
            }
            box.Text = plain.ToString();
            box.Select(0, plain.Length);
            box.SelectionFont = box.Font;
            box.SelectionColor = box.ForeColor;
            for (int k = 0; k < segs.Count; k++)
            {
                MarkSeg seg = segs[k];
                if (!seg.Bold && !seg.Underline && !seg.Red) { continue; }
                box.Select(seg.Start, seg.Length);
                FontStyle fs = FontStyle.Regular;
                if (seg.Bold) { fs |= FontStyle.Bold; }
                if (seg.Underline) { fs |= FontStyle.Underline; }
                if (fs != FontStyle.Regular)
                {
                    Font f = new Font(box.Font, fs);
                    markFonts.Add(f);
                    box.SelectionFont = f;
                }
                if (seg.Red) { box.SelectionColor = Color.FromArgb(192, 0, 0); }
            }
            box.Select(0, 0);
            box.ScrollToCaret();
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing)
            {
                foreach (Font f in markFonts) { try { f.Dispose(); } catch { } }
                markFonts.Clear();
            }
            base.Dispose(disposing);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            base.OnPaint(e);
            using (SolidBrush b = new SolidBrush(Color.FromArgb(57, 197, 187))) { e.Graphics.FillRectangle(b, 0, 0, Width, 4); }
        }

        protected override void OnKeyDown(KeyEventArgs e)
        {
            if (e.KeyCode == Keys.Escape) { this.DialogResult = DialogResult.Cancel; e.Handled = true; }
            base.OnKeyDown(e);
        }
    }

    public class AboutDialog : Form
    {
        public AboutDialog()
        {
            this.Text = "关于";
            this.FormBorderStyle = FormBorderStyle.FixedDialog;
            this.MaximizeBox = false;
            this.MinimizeBox = false;
            this.ShowInTaskbar = false;
            this.StartPosition = FormStartPosition.CenterParent;
            this.BackColor = Color.White;
            this.Font = new Font("Microsoft YaHei", 9f);
            int W = 620;
            this.ClientSize = new Size(W, 526);

            Label title = new Label();
            title.Text = "ZX297520 Web 扩展安装器";
            title.Font = new Font("Microsoft YaHei", 14f, FontStyle.Bold);
            title.ForeColor = Color.FromArgb(27, 95, 90);
            title.AutoSize = true;
            title.Location = new Point(24, 20);
            this.Controls.Add(title);

            Label sub = new Label();
            sub.Text = "版本 v" + Tools.Version + "  ·  By punguin-32k  ·  GNU Affero General Public License v3.0";
            sub.Font = new Font("Microsoft YaHei", 9f);
            sub.ForeColor = Color.FromArgb(122, 157, 153);
            sub.AutoSize = true;
            sub.Location = new Point(24, 54);
            this.Controls.Add(sub);

            TextBox txt = new TextBox();
            txt.Multiline = true;
            txt.ReadOnly = true;
            txt.BorderStyle = BorderStyle.FixedSingle;
            txt.BackColor = Color.FromArgb(248, 252, 252);
            txt.ForeColor = Color.FromArgb(44, 75, 72);
            txt.Font = new Font("Consolas", 9f);
            txt.WordWrap = true;
            txt.ScrollBars = ScrollBars.Vertical;
            txt.Text = Tools.LicenseNoticeText;
            txt.Bounds = new Rectangle(24, 84, W - 48, 286);
            txt.TabStop = false;
            this.Controls.Add(txt);

            Label cap1 = new Label();
            cap1.Text = "开源协议";
            cap1.ForeColor = Color.FromArgb(122, 157, 153);
            cap1.AutoSize = true;
            cap1.Location = new Point(24, 386);
            this.Controls.Add(cap1);
            LinkLabel lnk1 = new LinkLabel();
            lnk1.Text = "GNU Affero General Public License v3.0 (AGPL-3.0)";
            lnk1.AutoSize = true;
            lnk1.Location = new Point(96, 386);
            lnk1.LinkColor = Color.FromArgb(35, 122, 116);
            lnk1.ActiveLinkColor = Color.FromArgb(47, 162, 153);
            lnk1.LinkBehavior = LinkBehavior.HoverUnderline;
            lnk1.Click += delegate { try { Process.Start(Tools.LicenseUrl); } catch { } };
            this.Controls.Add(lnk1);

            Label cap2 = new Label();
            cap2.Text = "协议文档";
            cap2.ForeColor = Color.FromArgb(122, 157, 153);
            cap2.AutoSize = true;
            cap2.Location = new Point(24, 412);
            this.Controls.Add(cap2);
            LinkLabel lnk2 = new LinkLabel();
            lnk2.Text = Tools.LicenseUrl;
            lnk2.AutoSize = true;
            lnk2.Location = new Point(96, 412);
            lnk2.LinkColor = Color.FromArgb(35, 122, 116);
            lnk2.ActiveLinkColor = Color.FromArgb(47, 162, 153);
            lnk2.LinkBehavior = LinkBehavior.HoverUnderline;
            lnk2.Click += delegate { try { Process.Start(Tools.LicenseUrl); } catch { } };
            this.Controls.Add(lnk2);

            Label note = new Label();
            note.Text = "发布包内随附 LICENSE 文件（AGPL-3.0 完整协议文本）；问题反馈请前往项目仓库提交 issues。";
            note.ForeColor = Color.FromArgb(122, 157, 153);
            note.AutoSize = true;
            note.Location = new Point(24, 444);
            this.Controls.Add(note);

            ModernButton ok = new ModernButton();
            ok.Text = "关闭";
            ok.Primary = true;
            ok.Bounds = new Rectangle(W - 24 - 90, 474, 90, 36);
            ok.Click += delegate(object s, EventArgs e) { this.Close(); };
            this.Controls.Add(ok);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            base.OnPaint(e);
            using (SolidBrush b = new SolidBrush(Color.FromArgb(57, 197, 187))) { e.Graphics.FillRectangle(b, 0, 0, Width, 4); }
        }

        protected override void OnKeyDown(KeyEventArgs e)
        {
            if (e.KeyCode == Keys.Escape) { this.Close(); e.Handled = true; }
            base.OnKeyDown(e);
        }
    }

    public class MainForm : Form
    {
        BrandPanel brand;
        Panel right;
        Label lblTip;
        Label lblSerial, lblZcgmi, lblRoot, lblWeb, lblCr, lblSdk, lblExt, lblCtl;
        ModernButton btnConnect, btnInstall, btnUninstall, btnAbout;
        LinkLabel lnkWireless;
        Panel logWrap;
        TextBox txtLog;
        Session session = new Session();
        bool busy = false;
        bool connected = false;
        bool updateCheckDone = false;
        bool updateRequired = false;
        string latestVersion = "";

        static readonly Color CInk = Color.FromArgb(27, 95, 90);
        static readonly Color CValue = Color.FromArgb(44, 62, 60);
        static readonly Color CMuted = Color.FromArgb(122, 157, 153);
        static readonly Color COk = Color.FromArgb(47, 143, 107);
        static readonly Color CWarn = Color.FromArgb(176, 106, 27);
        static readonly Color CBad = Color.FromArgb(155, 61, 46);

        public MainForm()
        {
            this.Text = "ZX297520 Web 扩展安装器 v" + Tools.Version;
            this.ClientSize = new Size(920, 640);
            this.MinimumSize = new Size(880, 600);
            this.StartPosition = FormStartPosition.CenterScreen;
            this.BackColor = Color.White;
            this.Font = new Font("Microsoft YaHei", 9f);
            this.DoubleBuffered = true;

            right = new Panel();
            right.Dock = DockStyle.Fill;
            right.BackColor = Color.White;
            right.Paint += delegate(object s, PaintEventArgs pe)
            {
                using (SolidBrush b = new SolidBrush(Color.FromArgb(57, 197, 187))) { pe.Graphics.FillRectangle(b, 0, 0, right.Width, 4); }
            };
            right.Resize += delegate(object s, EventArgs e) { LayoutLog(); right.Invalidate(); };
            this.Controls.Add(right);

            brand = new BrandPanel();
            brand.Dock = DockStyle.Left;
            brand.Width = 330;
            brand.VersionLine = "安装器 v" + Tools.Version;
            this.Controls.Add(brand);
            this.Controls.Add(right);
            right.BringToFront();

            Label lblHead = new Label();
            lblHead.Text = "设备信息";
            lblHead.Font = new Font("Microsoft YaHei", 16f, FontStyle.Bold);
            lblHead.ForeColor = CInk;
            lblHead.AutoSize = true;
            lblHead.Location = new Point(28, 18);
            right.Controls.Add(lblHead);

            lblTip = new Label();
            lblTip.Text = "点击「连接设备」后自动填充以下固定项";
            lblTip.Font = new Font("Microsoft YaHei", 9f);
            lblTip.ForeColor = CMuted;
            lblTip.AutoSize = true;
            lblTip.Location = new Point(28, 54);
            right.Controls.Add(lblTip);

            lblSerial = AddField(right, "设备序列号", 28, 84, 102);
            lblZcgmi = AddField(right, "zcgmi", 308, 84, 382);
            lblRoot = AddField(right, "rootfs 类型", 28, 118, 102);
            lblWeb = AddField(right, "原版 Web", 308, 118, 382);
            lblCr = AddField(right, "固件版本", 28, 152, 102);
            lblSdk = AddField(right, "SDK 类型", 28, 186, 102);
            lblExt = AddField(right, "扩展状态", 28, 220, 102);
            lblCtl = AddField(right, "控制台状态", 308, 220, 382);

            btnConnect = new ModernButton();
            btnConnect.Text = "连接设备";
            btnConnect.Primary = true;
            btnConnect.Bounds = new Rectangle(28, 258, 112, 36);
            btnConnect.Click += OnDetectClick;
            right.Controls.Add(btnConnect);

            btnInstall = new ModernButton();
            btnInstall.Text = "安装 Web 扩展";
            btnInstall.Bounds = new Rectangle(150, 258, 132, 36);
            btnInstall.Enabled = false;
            btnInstall.Click += OnInstallClick;
            right.Controls.Add(btnInstall);

            btnUninstall = new ModernButton();
            btnUninstall.Text = "卸载 / 恢复";
            btnUninstall.Bounds = new Rectangle(292, 258, 118, 36);
            btnUninstall.Enabled = false;
            btnUninstall.Click += OnUninstallClick;
            right.Controls.Add(btnUninstall);

            btnAbout = new ModernButton();
            btnAbout.Text = "关于";
            btnAbout.Bounds = new Rectangle(right.ClientSize.Width - 28 - 72, 20, 72, 28);
            btnAbout.Click += delegate(object s, EventArgs e) { ShowAbout(); };
            right.Controls.Add(btnAbout);

            lnkWireless = new LinkLabel();
            lnkWireless.Text = "连接到无线adb设备";
            lnkWireless.AutoSize = true;
            lnkWireless.Font = new Font("Microsoft YaHei", 9f);
            lnkWireless.LinkColor = Color.FromArgb(35, 122, 116);
            lnkWireless.ActiveLinkColor = Color.FromArgb(47, 162, 153);
            lnkWireless.LinkBehavior = LinkBehavior.HoverUnderline;
            lnkWireless.Location = new Point(300, 26);
            lnkWireless.Click += delegate(object s, EventArgs e) { WirelessConnectAsync(); };
            right.Controls.Add(lnkWireless);

            Label lblLog = new Label();
            lblLog.Text = "日志";
            lblLog.Font = new Font("Microsoft YaHei", 9f);
            lblLog.ForeColor = Color.FromArgb(68, 102, 102);
            lblLog.AutoSize = true;
            lblLog.Location = new Point(28, 310);
            right.Controls.Add(lblLog);

            logWrap = new Panel();
            logWrap.BackColor = Color.FromArgb(188, 220, 216);
            logWrap.Padding = new Padding(1);
            right.Controls.Add(logWrap);

            txtLog = new TextBox();
            txtLog.Multiline = true;
            txtLog.ReadOnly = true;
            txtLog.BorderStyle = BorderStyle.None;
            txtLog.BackColor = Color.FromArgb(248, 252, 252);
            txtLog.ForeColor = Color.FromArgb(44, 75, 72);
            txtLog.Font = new Font("Consolas", 9.5f);
            txtLog.WordWrap = false;
            txtLog.ScrollBars = ScrollBars.Vertical;
            txtLog.Dock = DockStyle.Fill;
            logWrap.Controls.Add(txtLog);
            LayoutLog();
            foreach (string line in Tools.LicenseLines) { AppendLog(line); }
            AppendLog("");
            session.OnLog = delegate(string s) { AppendLog(s); };
            CheckUpdateAsync();
        }

        void ShowAbout()
        {
            using (AboutDialog dlg = new AboutDialog())
            {
                dlg.ShowDialog(this);
            }
        }

        void CheckUpdateAsync()
        {
            Thread t = new Thread(delegate()
            {
                string remote = Tools.FetchLatestVersion();
                bool newer = remote.Length > 0 && Tools.CompareVersion(remote, Tools.Version) > 0;
                try
                {
                    this.Invoke(new MethodInvoker(delegate
                    {
                        if (newer)
                        {
                            updateRequired = true;
                            latestVersion = remote;
                            brand.UpdateLine = "发现新版本 v" + remote;
                            brand.RefreshText();
                            AppendLog("发现新版本 v" + remote + "（当前 v" + Tools.Version + "），当前版本已停止安装，请前往 GitHub Releases 下载新版本: " + Tools.ReleasesUrl);
                        }
                        updateCheckDone = true;
                        RefreshButtons();
                        if (!busy) { ApplyIdleTip(); }
                    }));
                }
                catch { }
            });
            t.IsBackground = true;
            t.Start();
        }

        void RefreshButtons()
        {
            if (this.InvokeRequired)
            {
                this.Invoke(new MethodInvoker(RefreshButtons));
                return;
            }
            btnConnect.Enabled = !busy;
            btnInstall.Enabled = !busy && connected && updateCheckDone && DeviceSupported();
            btnUninstall.Enabled = !busy && connected;
            if (lnkWireless != null) { lnkWireless.Enabled = !busy; }
        }

        bool DeviceSupported()
        {
            return session.Dev != null && session.Dev.CpuOk && Tools.IsSupportedRootFs(session.Dev.RootFs);
        }

        string RootFsName()
        {
            return (session.Dev != null && session.Dev.RootFs.Length > 0) ? session.Dev.RootFs : "未知";
        }

        string IdleTip()
        {
            if (updateRequired)
            {
                return "发现新版本 v" + latestVersion + "，当前版本已停止安装，请前往 GitHub Releases 下载新版本";
            }
            if (connected && session.Dev != null && !session.Dev.CpuOk)
            {
                return "设备校验失败：目标设备必须为 ZX297520 ARMv7（/proc/cpuinfo 未匹配）";
            }
            if (connected && session.Dev != null && session.Dev.RootFs == "squashfs" && session.Dev.SquashRepeat)
            {
                return "SquashFS 固件已内置 z39webd，禁止重复安装；请刷回原始版本固件（还原到原始版本）后再安装";
            }
            if (connected && !DeviceSupported())
            {
                return "当前设备 rootfs 为 " + RootFsName() + "，安装器尚未适配，仅支持 jffs2 / ubifs / squashfs 设备，无法安装";
            }
            return connected ? "已连接设备，可执行安装或卸载操作" : "点击「连接设备」后自动填充以下固定项";
        }

        void ApplyIdleTip()
        {
            if (this.InvokeRequired)
            {
                this.Invoke(new MethodInvoker(ApplyIdleTip));
                return;
            }
            SetTip(IdleTip());
            if (updateRequired || (connected && (!DeviceSupported() || (session.Dev != null && session.Dev.SquashRepeat)))) { lblTip.ForeColor = CWarn; }
        }

        void ShowUpdateRequired()
        {
            string msg = "当前版本 v" + Tools.Version + " 已停止安装。\n\n" +
                "发现新版本 v" + latestVersion + "，请前往 GitHub Releases 下载新版本：\n" +
                Tools.ReleasesUrl + "\n\n是否立即打开发布页面？";
            DialogResult r = MessageBox.Show(this, msg, "需要更新", MessageBoxButtons.YesNo, MessageBoxIcon.Information);
            if (r == DialogResult.Yes)
            {
                try { Process.Start(Tools.ReleasesUrl); } catch { }
            }
        }

        string ConsoleUrl()
        {
            string host = "";
            if (session != null && session.Dev != null && !string.IsNullOrEmpty(session.Dev.Serial))
            {
                string ser = session.Dev.Serial;
                int c = ser.IndexOf(':');
                if (c > 0) { host = ser.Substring(0, c); }
            }
            if (host.Length == 0)
            {
                List<string> gws = Tools.GetGatewayIPs();
                for (int i = 0; i < gws.Count; i++)
                {
                    if (Tools.TcpPortOpen(gws[i], 39, 500)) { host = gws[i]; break; }
                }
                if (host.Length == 0 && gws.Count > 0) { host = gws[0]; }
            }
            if (host.Length == 0) { host = "192.168.100.1"; }
            return "http://" + host + ":39/";
        }

        void ShowInstallSuccess()
        {
            string url = ConsoleUrl();
            string msg = "zte_39_web(v" + Tools.Version + ") 安装成功！\n\n" +
                "请刷新原版 Web 页面（Ctrl+F5）查看扩展菜单。\n\n" +
                "是否立即打开 39 控制台页面？\n" + url;
            DialogResult r = MessageBox.Show(this, msg, "安装成功", MessageBoxButtons.YesNo, MessageBoxIcon.Information);
            if (r == DialogResult.Yes)
            {
                try { Process.Start(url); } catch { }
            }
        }

        void ShowInstallFailed(string reason)
        {
            string detail = reason == null ? "" : reason.Trim();
            if (detail.Length == 0) { detail = "未知错误"; }
            MessageBox.Show(this, "zte_39_web(v" + Tools.Version + ") 安装失败。\n\n" + detail +
                "\n\n请查看安装日志了解详细信息。", "安装失败", MessageBoxButtons.OK, MessageBoxIcon.Error);
        }

        string ChooseWireless(List<string> candidates)
        {
            if (candidates == null || candidates.Count == 0) { return null; }
            if (candidates.Count == 1) { return candidates[0]; }
            string picked = null;
            if (this.InvokeRequired)
            {
                this.Invoke(new MethodInvoker(delegate { picked = PickWirelessOnUi(candidates); }));
            }
            else
            {
                picked = PickWirelessOnUi(candidates);
            }
            return picked;
        }

        string PickWirelessOnUi(List<string> candidates)
        {
            using (WirelessSelectDialog dlg = new WirelessSelectDialog(candidates))
            {
                if (dlg.ShowDialog(this) == DialogResult.OK) { return dlg.Selected; }
            }
            return null;
        }

        void WirelessConnectAsync()
        {
            if (busy) { return; }
            SetBusy(true);
            SetTip("正在搜索开放的无线 ADB 端口...");
            Thread t = new Thread(delegate()
            {
                bool connectedAny = false;
                try
                {
                    AppendLog("=== 连接无线 ADB 设备 ===");
                    List<string> conn = session.ScanWirelessGateways(delegate(string sl) { AppendLog(sl); }, ChooseWireless);
                    connectedAny = conn != null && conn.Count > 0;
                    if (connectedAny) { AppendLog("无线 ADB 连接成功，开始检测设备..."); }
                    else { AppendLog("未找到可连接的无线 ADB 设备"); }
                }
                catch (Exception ex)
                {
                    AppendLog("[异常] " + ex.Message);
                }
                finally
                {
                    SetBusy(false);
                }
                try
                {
                    this.BeginInvoke(new MethodInvoker(delegate
                    {
                        if (connectedAny) { DetectAsync(true); }
                        else { SetTip("未找到可连接的无线 ADB 设备"); }
                    }));
                }
                catch { }
            });
            t.IsBackground = true;
            t.Start();
        }

        void LayoutLog()
        {
            if (right == null || logWrap == null) { return; }
            if (btnAbout != null) { btnAbout.Bounds = new Rectangle(right.ClientSize.Width - 28 - 72, 20, 72, 28); }
            if (lnkWireless != null)
            {
                int lx = right.ClientSize.Width - 28 - 72 - 16 - lnkWireless.PreferredWidth;
                if (lx < 150) { lx = 150; }
                lnkWireless.Location = new Point(lx, 26);
            }
            int w = right.ClientSize.Width - 56;
            int h = right.ClientSize.Height - 331 - 22;
            if (w < 100 || h < 40) { return; }
            logWrap.Bounds = new Rectangle(28, 331, w, h);
        }

        static Label AddField(Panel parent, string caption, int capX, int y, int valX)
        {
            Label c = new Label();
            c.Text = caption;
            c.Font = new Font("Microsoft YaHei", 9f);
            c.ForeColor = CMuted;
            c.AutoSize = false;
            c.Bounds = new Rectangle(capX, y, 74, 22);
            c.TextAlign = ContentAlignment.MiddleLeft;
            parent.Controls.Add(c);
            Label v = new Label();
            v.Text = "--";
            v.Font = new Font("Microsoft YaHei", 9.5f);
            v.ForeColor = CValue;
            v.AutoSize = true;
            v.Location = new Point(valX, y + 2);
            parent.Controls.Add(v);
            return v;
        }

        static string OrDash(string s) { return string.IsNullOrEmpty(s) ? "--" : s; }
        static string UpperOrDash(string s) { return string.IsNullOrEmpty(s) ? "--" : s.ToUpperInvariant(); }

        void ClearDeviceInfo()
        {
            Label[] v = new Label[] { lblSerial, lblZcgmi, lblRoot, lblWeb, lblCr, lblSdk, lblExt, lblCtl };
            for (int i = 0; i < v.Length; i++) { v[i].Text = "--"; v[i].ForeColor = CValue; }
        }

        void UpdateDeviceInfo(DeviceInfo d)
        {
            lblSerial.Text = OrDash(d.Serial);
            lblCr.Text = OrDash(d.CrVersion);
            lblRoot.Text = OrDash(d.RootFs);
            lblRoot.ForeColor = Tools.IsSupportedRootFs(d.RootFs) ? CValue : CBad;
            lblZcgmi.Text = OrDash(d.Zcgmi);
            lblSdk.Text = OrDash(d.Sdk);
            if (d.WebIndex.Length > 0) { lblWeb.Text = "/etc_ro/web (OK)"; lblWeb.ForeColor = CValue; }
            else { lblWeb.Text = "/etc_ro/web 未找到"; lblWeb.ForeColor = CBad; }
            if (d.Installed)
            {
                bool bakedExt = d.RootFs == "squashfs" && d.BakedZ39;
                lblExt.Text = bakedExt ? "已固化（固件内置）" : "已安装";
                lblExt.ForeColor = (d.RootFs == "squashfs" && d.SquashRepeat) ? CWarn : COk;
            }
            else { lblExt.Text = "未安装"; lblExt.ForeColor = CWarn; }
            if (d.HasConsole)
            {
                bool bakedCtl = d.RootFs == "squashfs" && d.BakedConsole;
                lblCtl.Text = bakedCtl ? "已固化（固件内置）" : "已安装";
                lblCtl.ForeColor = bakedCtl ? CWarn : COk;
            }
            else { lblCtl.Text = "未安装"; lblCtl.ForeColor = CWarn; }
        }

        void AppendLog(string s)
        {
            if (this.InvokeRequired)
            {
                this.Invoke(new MethodInvoker(delegate { AppendLog(s); }));
                return;
            }
            txtLog.AppendText(s + "\r\n");
            txtLog.SelectionStart = txtLog.TextLength;
            txtLog.SelectionLength = 0;
            txtLog.ScrollToCaret();
        }

        void SetTip(string s)
        {
            if (this.InvokeRequired)
            {
                this.Invoke(new MethodInvoker(delegate { SetTip(s); }));
                return;
            }
            lblTip.Text = s;
            lblTip.ForeColor = CMuted;
        }

        void SetBusy(bool b)
        {
            if (this.InvokeRequired)
            {
                this.Invoke(new MethodInvoker(delegate { SetBusy(b); }));
                return;
            }
            busy = b;
            RefreshButtons();
            Cursor = b ? Cursors.WaitCursor : Cursors.Default;
        }

        void SetConnectedUi(DeviceInfo dev)
        {
            brand.GreetLead = "已连接，";
            brand.GreetHighlight = dev.Serial;
            brand.SubText = OrDash(dev.CrVersion);
            brand.SmallText = "ZX297520 · " + UpperOrDash(dev.RootFs) + " · " + UpperOrDash(dev.Zcgmi);
            brand.RefreshText();
        }

        void SetDisconnectedUi()
        {
            brand.GreetLead = "未连接";
            brand.GreetHighlight = "";
            brand.SubText = "等待连接设备";
            brand.SmallText = "ZX297520 · -- · --";
            brand.RefreshText();
        }

        void RestoreIdleTip()
        {
            ApplyIdleTip();
        }

        void DetectAsync(bool showLog)
        {
            if (busy) { return; }
            SetBusy(true);
            SetTip("正在搜索已连接的设备...");
            Thread t = new Thread(delegate()
            {
                try
                {
                    if (showLog) { AppendLog("=== 连接设备 ==="); }
                    string raw;
                    List<AdbDevice> devs = session.ListDeviceInfos(out raw);
                    bool hasUsb = false;
                    for (int di = 0; di < devs.Count; di++)
                    {
                        if (!Session.IsWirelessSerial(devs[di].Serial)) { hasUsb = true; break; }
                    }
                    if (!hasUsb && devs.Count == 0)
                    {
                        if (showLog) { AppendLog("未找到 USB 连接的 ADB 设备，开始扫描本机网卡网关端口 5555..."); }
                        session.ScanWirelessGateways(delegate(string sl)
                        {
                            if (showLog) { AppendLog(sl); }
                        }, ChooseWireless);
                        devs = session.ListDeviceInfos(out raw);
                    }
                    if (devs.Count == 0)
                    {
                        List<SerialPortInfo> sport = Tools.GetSerialPorts();
                        if (sport.Count == 0)
                        {
                            if (showLog) { AppendLog("USB ADB 与无线 ADB 均未连接，且未检测到可用串口，跳过 AT 后门唤醒"); }
                        }
                        else
                        {
                            if (showLog) { AppendLog("USB ADB 与无线 ADB 均未连接，检测到 " + sport.Count + " 个串口，尝试通过 AT 后门唤醒 adbd（最后手段）..."); }
                            SerialPortInfo chosenPort = null;
                            this.Invoke(new MethodInvoker(delegate
                            {
                                using (SerialPortSelectDialog dlg = new SerialPortSelectDialog(sport))
                                {
                                    if (dlg.ShowDialog(this) == DialogResult.OK) { chosenPort = dlg.Selected; }
                                }
                            }));
                            if (chosenPort == null)
                            {
                                if (showLog) { AppendLog("已取消串口选择，跳过 AT 后门唤醒"); }
                            }
                            else
                            {
                                if (showLog) { AppendLog("已选择串口: " + chosenPort.DisplayLine()); }
                                bool sent = session.WakeAdbdViaSerial(chosenPort.PortName, delegate(string sl)
                                {
                                    if (showLog) { AppendLog(sl); }
                                });
                                if (sent && session.WaitForGatewayPort5555(delegate(string sl)
                                {
                                    if (showLog) { AppendLog(sl); }
                                }, 8000))
                                {
                                    Thread.Sleep(300);
                                    session.ScanWirelessGateways(delegate(string sl)
                                    {
                                        if (showLog) { AppendLog(sl); }
                                    }, ChooseWireless);
                                    devs = session.ListDeviceInfos(out raw);
                                }
                            }
                        }
                    }
                    if (devs.Count == 0)
                    {
                        string msg = "未找到处于 device 状态的 ADB 设备。\n请确认已安装 ADB 驱动、设备已开启 ADB 调试，或设备已开启无线 ADB（本机网卡网关端口 5555 可达）。";
                        if (showLog) { AppendLog("检测失败：" + msg); }
                        this.Invoke(new MethodInvoker(delegate
                        {
                            connected = false;
                            ClearDeviceInfo();
                            SetDisconnectedUi();
                            SetTip("连接失败，请检查 USB/无线 ADB 连接与驱动");
                        }));
                        return;
                    }
                    AdbDevice chosen = null;
                    while (true)
                    {
                        bool needDialog = devs.Count > 1;
                        bool wirelessReq = false;
                        AdbDevice picked = null;
                        if (!needDialog && devs.Count == 1)
                        {
                            picked = devs[0];
                            if (showLog)
                            {
                                string autoId = picked.Imei.Length > 0 ? picked.Imei : "未知 IMEI";
                                AppendLog("仅检测到 1 台设备，自动选择: " + autoId + " · " + picked.Serial);
                            }
                        }
                        this.Invoke(new MethodInvoker(delegate
                        {
                            if (needDialog)
                            {
                                using (DeviceSelectDialog dlg = new DeviceSelectDialog(devs))
                                {
                                    DialogResult dr = dlg.ShowDialog(this);
                                    if (dr == DialogResult.OK) { picked = dlg.Selected; }
                                    else if (dlg.WirelessRequested) { wirelessReq = true; }
                                }
                            }
                            if (picked != null)
                            {
                                SetTip("正在检测设备...");
                                brand.GreetLead = "正在连接设备...";
                                brand.GreetHighlight = "";
                                brand.SubText = "请稍候";
                                brand.SmallText = "ZX297520 · -- · --";
                                brand.RefreshText();
                            }
                            else if (wirelessReq)
                            {
                                SetTip("正在连接无线 ADB 设备...");
                                brand.GreetLead = "正在连接无线 ADB 设备...";
                                brand.GreetHighlight = "";
                                brand.SubText = "请稍候";
                                brand.SmallText = "ZX297520 · -- · --";
                                brand.RefreshText();
                            }
                            else
                            {
                                if (showLog) { AppendLog("已取消选择设备"); }
                                RestoreIdleTip();
                            }
                        }));
                        if (picked != null)
                        {
                            chosen = picked;
                            break;
                        }
                        if (!wirelessReq) { return; }
                        if (showLog) { AppendLog("选择连接到无线 ADB 设备，开始扫描本机网卡网关端口 5555..."); }
                        session.ScanWirelessGateways(delegate(string sl) { if (showLog) { AppendLog(sl); } }, ChooseWireless);
                        devs = session.ListDeviceInfos(out raw);
                        if (devs.Count == 0)
                        {
                            if (showLog) { AppendLog("未找到可连接的无线 ADB 设备"); }
                            this.Invoke(new MethodInvoker(delegate
                            {
                                connected = false;
                                ClearDeviceInfo();
                                SetDisconnectedUi();
                                SetTip("未找到可连接的无线 ADB 设备");
                            }));
                            return;
                        }
                    }
                    string msg2;
                    bool ok = session.DetectDevice(chosen.Serial, out msg2);
                    if (showLog)
                    {
                        string id = chosen.Imei.Length > 0 ? chosen.Imei : "未知 IMEI";
                        session.Log.Add(ok ? ("检测成功: " + id + " · " + chosen.Serial) : "检测失败：" + msg2);
                        foreach (string l in session.Log) { AppendLog(l); }
                        session.Log.Clear();
                    }
                    if (ok && session.Dev != null && !Tools.IsSupportedRootFs(session.Dev.RootFs))
                    {
                        AppendLog("当前设备 rootfs 为 " + session.Dev.RootFs + "，安装器尚未适配，已禁用安装（仅支持 jffs2 / ubifs / squashfs 设备）");
                    }
                    this.Invoke(new MethodInvoker(delegate
                    {
                        if (ok && session.Dev != null)
                        {
                            connected = true;
                            UpdateDeviceInfo(session.Dev);
                            SetConnectedUi(session.Dev);
                            ApplyIdleTip();
                        }
                        else
                        {
                            connected = false;
                            ClearDeviceInfo();
                            SetDisconnectedUi();
                            if (session.Dev != null && !session.Dev.CpuOk)
                            {
                                SetTip("设备校验失败：目标设备必须为 ZX297520 ARMv7");
                            }
                            else
                            {
                                SetTip("连接失败，请检查 USB/无线 ADB 连接与驱动（无线需网关 5555 可达）");
                            }
                        }
                    }));
                }
                catch (Exception ex)
                {
                    AppendLog("[异常] " + ex.Message);
                }
                finally
                {
                    SetBusy(false);
                }
            });
            t.IsBackground = true;
            t.Start();
        }

        void OnDetectClick(object sender, EventArgs e)
        {
            DetectAsync(true);
        }

        void OnInstallClick(object sender, EventArgs e)
        {
            if (busy) { return; }
            if (updateRequired) { ShowUpdateRequired(); return; }
            if (!connected) { return; }
            if (session.Dev != null && session.Dev.RootFs == "squashfs" && session.Dev.SquashRepeat)
            {
                AppendLog("已拒绝安装：SquashFS 重复安装检查未通过（" + Session.SquashRepeatOneLine(session.Dev) + "），请先还原到原始版本");
                MessageBox.Show(this, Session.SquashRepeatMessage(session.Dev), "无法重复安装", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                return;
            }
            if (!DeviceSupported())
            {
                if (session.Dev != null && !session.Dev.CpuOk)
                {
                    MessageBox.Show(this, "设备校验失败：目标设备必须为 ZX297520 ARMv7。\n/proc/cpuinfo: " + session.Dev.CpuSummary + "\n无法安装 Web 扩展。", "不支持的设备", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                }
                else
                {
                    MessageBox.Show(this, "当前设备 rootfs 为 " + RootFsName() + "，安装器尚未适配，仅支持 jffs2 / ubifs / squashfs 设备。\n无法安装 Web 扩展。", "不支持的设备", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                }
                return;
            }
            if (MessageBox.Show("是否确认安装zte_39_web(v" + Tools.Version + ")?", "安装 Web 扩展", MessageBoxButtons.OKCancel) != DialogResult.OK) { return; }
            SetBusy(true);
            SetTip("正在安装 Web 扩展...");
            Thread t = new Thread(delegate()
            {
                try
                {
                    session.Log.Clear();
                    AppendLog("=== 安装 ===");
                    string err = "";
                    bool ok = false;
                    try { ok = session.Install(out err); }
                    catch (Exception ex) { ok = false; err = "[异常] " + ex.Message; }
                    session.Log.Clear();
                    if (ok)
                    {
                        AppendLog("安装成功。请刷新原版 Web 页面（Ctrl+F5）查看扩展菜单。");
                        this.Invoke(new MethodInvoker(delegate
                        {
                            if (session.Dev != null)
                            {
                                session.Dev.Installed = true;
                                session.Dev.HasConsole = true;
                                UpdateDeviceInfo(session.Dev);
                            }
                            SetTip("安装完成，请刷新原版 Web 页面（Ctrl+F5）");
                            SetBusy(false);
                            ShowInstallSuccess();
                        }));
                    }
                    else
                    {
                        if (err == null) { err = ""; }
                        AppendLog("安装失败：" + err);
                        this.Invoke(new MethodInvoker(delegate
                        {
                            SetTip("安装失败，请查看下方日志");
                            SetBusy(false);
                            ShowInstallFailed(err);
                        }));
                    }
                }
                catch (Exception ex)
                {
                    AppendLog("[异常] " + ex.Message);
                    try
                    {
                        this.Invoke(new MethodInvoker(delegate
                        {
                            SetTip("安装失败，请查看下方日志");
                            SetBusy(false);
                            ShowInstallFailed("[异常] " + ex.Message);
                        }));
                    }
                    catch { }
                }
                finally
                {
                    SetBusy(false);
                }
            });
            t.IsBackground = true;
            t.Start();
        }

        void OnUninstallClick(object sender, EventArgs e)
        {
            if (busy) { return; }
            if (!connected) { return; }
            if (session.Dev != null && session.Dev.RootFs == "squashfs" && session.Dev.BakedZ39)
            {
                MessageBox.Show(this, Session.SquashBakedUninstallMessage(session.Dev), "无法卸载", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                return;
            }
            if (MessageBox.Show("将卸载 zte_39_web(v" + Tools.Version + ") 并恢复备份的 index.html 与 /sbin/rm_dev.sh，继续？", "卸载 Web 扩展", MessageBoxButtons.OKCancel) != DialogResult.OK) { return; }
            SetBusy(true);
            SetTip("正在卸载并恢复原版文件...");
            Thread t = new Thread(delegate()
            {
                try
                {
                    session.Log.Clear();
                    AppendLog("=== 卸载 ===");
                    string err;
                    bool ok = session.Uninstall(out err);
                    session.Log.Clear();
                    if (ok)
                    {
                        this.Invoke(new MethodInvoker(delegate
                        {
                            if (session.Dev != null)
                            {
                                session.Dev.Installed = false;
                                session.Dev.HasConsole = false;
                                UpdateDeviceInfo(session.Dev);
                            }
                            SetTip("已卸载并恢复原版文件");
                        }));
                    }
                    else
                    {
                        AppendLog("卸载失败：" + err);
                        SetTip("卸载失败，请查看下方日志");
                    }
                }
                catch (Exception ex)
                {
                    AppendLog("[异常] " + ex.Message);
                }
                finally
                {
                    SetBusy(false);
                }
            });
            t.IsBackground = true;
            t.Start();
        }

        static void RunCli(string mode)
        {
            Session s = new Session();
            foreach (string l in Tools.LicenseLines) { s.Say(l); }
            s.Say("");
            string err = "";
            bool ok = true;
            if (mode == "detect")
            {
                string dmsg;
                ok = s.Detect(out dmsg);
                s.Say(dmsg);
            }
            else
            {
                bool refused = false;
                if (mode == "install")
                {
                    string remote = Tools.FetchLatestVersion();
                    if (remote.Length > 0 && Tools.CompareVersion(remote, Tools.Version) > 0)
                    {
                        s.Say("发现新版本 v" + remote + "（当前 v" + Tools.Version + "），当前版本已停止安装，请前往 GitHub Releases 下载新版本: " + Tools.ReleasesUrl);
                        ok = false;
                        refused = true;
                    }
                }
                if (!refused)
                {
                    string dmsg;
                    if (!s.Detect(out dmsg)) { s.Say(dmsg); ok = false; }
                    else if (mode == "install")
                    {
                        if (!Tools.IsSupportedRootFs(s.Dev.RootFs))
                        {
                            s.Say("当前设备 rootfs 为 " + s.Dev.RootFs + "，安装器尚未适配，已拒绝安装（仅支持 jffs2 / ubifs / squashfs 设备）");
                            ok = false;
                        }
                        else if (s.Dev.RootFs == "squashfs" && s.Dev.SquashRepeat)
                        {
                            s.Say(Session.SquashRepeatMessage(s.Dev));
                            ok = false;
                        }
                        else { ok = s.Install(out err); }
                    }
                    else { ok = s.Uninstall(out err); }
                    if (!ok && err.Length > 0) { s.Say("错误: " + err); }
                }
            }
            StringBuilder sb = new StringBuilder();
            foreach (string l in s.Log) { sb.AppendLine(l); }
            sb.AppendLine(ok ? "RESULT=OK" : "RESULT=FAIL");
            string text = sb.ToString();
            try { File.WriteAllText(Path.Combine(Tools.BaseDir, "installer.log"), text, Encoding.UTF8); } catch { }
            Tools.WriteConsole(text);
            Environment.Exit(ok ? 0 : 1);
        }

        static void RunHelp()
        {
            StringBuilder sb = new StringBuilder();
            sb.AppendLine("Z39WebInstaller v" + Tools.Version);
            sb.AppendLine("ZX297520 Web extension installer (z39webd + web hook + standalone console)");
            sb.AppendLine();
            sb.AppendLine("Usage: Z39WebInstaller.exe [--help | --auto-detect | --auto-install | --auto-uninstall]");
            sb.AppendLine("  (no arguments)     launch the GUI");
            sb.AppendLine("  --help, -h         show this help, version and license notice");
            sb.AppendLine("  --auto-detect      detect the connected device and write installer.log");
            sb.AppendLine("  --auto-install     detect and install the web extension");
            sb.AppendLine("  --auto-uninstall   uninstall / restore stock files");
            sb.AppendLine("  Wireless ADB: when no USB ADB device is found, scans the IPv4 default");
            sb.AppendLine("  gateways of local NICs on TCP 5555 and runs adb connect <gateway>:5555.");
            sb.AppendLine("  AT wake (last resort): if neither USB nor wireless ADB is available and a");
            sb.AppendLine("  serial AT port exists, probes at+rkill=99999999 (OK => rkill, error => zkill),");
            sb.AppendLine("  sends the nv set persist/service.adb.tcp.port=5555 + 'adbd &' backdoor commands,");
            sb.AppendLine("  then waits for TCP 5555 and connects. In the GUI a serial port chooser is shown;");
            sb.AppendLine("  the CLI auto-selects the AT Interface port.");
            sb.AppendLine();
            foreach (string l in Tools.LicenseLines) { sb.AppendLine(l); }
            string text = sb.ToString();
            try { File.WriteAllText(Path.Combine(Tools.BaseDir, "installer.log"), text, Encoding.UTF8); } catch { }
            Tools.WriteConsole(text);
            Environment.Exit(0);
        }

        [STAThread]
        static void Main(string[] args)
        {
            string mode = "";
            bool help = false;
            foreach (string a in args)
            {
                if (a == "--auto-install") { mode = "install"; }
                else if (a == "--auto-uninstall") { mode = "uninstall"; }
                else if (a == "--auto-detect") { mode = "detect"; }
                else if (a == "--help" || a == "-h") { help = true; }
            }
            if (help) { RunHelp(); return; }
            if (mode.Length > 0) { RunCli(mode); return; }
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            using (AnnouncementDialog announcement = new AnnouncementDialog())
            {
                if (announcement.ShowDialog() != DialogResult.OK) { return; }
            }
            Application.Run(new MainForm());
        }
    }
}
