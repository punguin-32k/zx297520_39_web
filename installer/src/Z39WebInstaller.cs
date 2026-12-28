// ZX297520 z39ext web hook installer (Windows 7+ / .NET Framework 3.5)
// Builds with the .NET 3.5 csc.exe into a CLR v2 WinForms executable.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Net;
using System.Text;
using System.Threading;
using System.Windows.Forms;

namespace Z39Web
{
    public static class Tools
    {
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

        public static int Run(string file, string args, out string output, int timeoutMs)
        {
            output = "";
            ProcessStartInfo psi = new ProcessStartInfo(file, args);
            psi.UseShellExecute = false;
            psi.CreateNoWindow = true;
            psi.RedirectStandardOutput = true;
            psi.RedirectStandardError = true;
            psi.WorkingDirectory = BaseDir;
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
        public string RootFs = "";
        public string RootMount = "";
        public string Sdk = "";
        public bool BandSelectionSdk = false;
        public string WebIndex = "";
    }

    public class Session
    {
        public string AdbPath;
        public DeviceInfo Dev;
        public List<string> Log = new List<string>();

        public void Say(string s)
        {
            Log.Add(s);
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

        public bool Detect(out string msg)
        {
            msg = "";
            if (AdbPath == null) { AdbPath = Tools.FindAdb(); }
            string raw;
            List<string> devs = ListDevices(out raw);
            if (devs.Count == 0)
            {
                msg = "未找到处于 device 状态的 ADB 设备。\n请确认已安装 ADB 驱动、设备已开启 ADB 调试。";
                return false;
            }
            Dev = new DeviceInfo();
            Dev.Serial = devs[0];
            string o;
            Shell(Dev.Serial, "cat /proc/cmdline", out o);
            Shell(Dev.Serial, "cat /proc/mounts", out o);
            string mounts = o;

            // rootfs type
            Dev.RootFs = "unknown";
            string[] ml = mounts.Replace("\r", "").Split('\n');
            foreach (string ln in ml)
            {
                if (ln.StartsWith("/dev/root / ") || ln.StartsWith("/dev/root /"))
                {
                    Dev.RootMount = ln.Trim();
                    if (ln.IndexOf("jffs2") >= 0) { Dev.RootFs = "jffs2"; }
                    else if (ln.IndexOf("squashfs") >= 0) { Dev.RootFs = "squashfs"; }
                    break;
                }
            }
            // cr_version
            Shell(Dev.Serial, "nv get cr_version", out o);
            Dev.CrVersion = FirstLine(o);
            // web index
            Shell(Dev.Serial, "ls /etc_ro/web/index.html", out o);
            Dev.WebIndex = (o.IndexOf("index.html") >= 0) ? "/etc_ro/web/index.html" : "";
            // sdk signature: band_selection menu entry
            Shell(Dev.Serial, "grep -c band_selection /etc_ro/web/js/ext/menu.js", out o);
            Dev.BandSelectionSdk = o.Trim() != "0" && o.IndexOf("band_selection") >= 0;
            Dev.Sdk = Dev.BandSelectionSdk ? "ZX297520 F231/band_selection SDK" : "ZX297520 MZ805 SDK";

            StringBuilder mb = new StringBuilder();
            mb.Append("设备: ").Append(Dev.Serial).Append("\n");
            mb.Append("固件: ").Append(Dev.CrVersion).Append("\n");
            mb.Append("rootfs: ").Append(Dev.RootFs).Append("  (").Append(Dev.RootMount).Append(")\n");
            mb.Append("Web: ").Append(Dev.WebIndex.Length > 0 ? "/etc_ro/web (OK)" : "/etc_ro/web 未找到").Append("\n");
            mb.Append("SDK: ").Append(Dev.Sdk);
            msg = mb.ToString();
            return Dev.WebIndex.Length > 0;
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
            string S = Dev.Serial;
            string payload = FindPayload();
            if (!File.Exists(Path.Combine(payload, "z39webd")))
            {
                err = "缺少 payload/z39webd（请把发布包完整解压）";
                return false;
            }
            if (Dev.RootFs != "jffs2")
            {
                err = "当前 rootfs 类型为 " + Dev.RootFs + "，本版本仅支持 jffs2 设备（remount rw 后写入）。";
                return false;
            }
            string o;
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
            string prep = "#!/bin/sh\n" +
                "mkdir -p /mnt/userdata/z39_bak\n" +
                "[ -f /mnt/userdata/z39_bak/index.html.stock ] || cp /etc_ro/web/index.html /mnt/userdata/z39_bak/index.html.stock\n" +
                "[ -f /mnt/userdata/z39_bak/rc.stock ] || cp /etc/rc /mnt/userdata/z39_bak/rc.stock\n" +
                "mkdir -p /etc_ro/web/js/z39ext /etc_ro/web/subpg/z39ext /usr/bin\n" +
                "echo PREP_OK\n";
            if (!RunRemoteScript(S, "z39prep.sh", prep, out o)) { err = "准备步骤失败: " + o; return false; }
            Say("备份与目录准备完成");

            // 3. push z39webd
            if (!Push(S, Path.Combine(payload, "z39webd"), "/usr/bin/z39webd", out o)) { err = "推送 z39webd 失败: " + o; return false; }
            Shell(S, "chmod 755 /usr/bin/z39webd", out o);
            Say("z39webd 已推送 (/usr/bin/z39webd)");

            // 4. push web hook files
            string jsDir = Path.Combine(payload, "js");
            if (Directory.Exists(Path.Combine(jsDir, "z39ext")))
            {
                foreach (string f in Directory.GetFiles(Path.Combine(jsDir, "z39ext")))
                {
                    string name = Path.GetFileName(f);
                    if (!Push(S, f, "/etc_ro/web/js/z39ext/" + name, out o)) { err = "推送 " + name + " 失败: " + o; return false; }
                }
            }
            string subDir = Path.Combine(payload, "subpg");
            if (Directory.Exists(Path.Combine(subDir, "z39ext")))
            {
                foreach (string f in Directory.GetFiles(Path.Combine(subDir, "z39ext")))
                {
                    string name = Path.GetFileName(f);
                    if (!Push(S, f, "/etc_ro/web/subpg/z39ext/" + name, out o)) { err = "推送 " + name + " 失败: " + o; return false; }
                }
            }
            Say("web_hook 文件已推送");

            // 5. inject index.html (pull - edit - push)
            string tmp = Path.Combine(Path.GetTempPath(), "z39inst_" + DateTime.Now.Ticks.ToString());
            Directory.CreateDirectory(tmp);
            try
            {
                Shell(S, "grep -c z39ext/hook.js /etc_ro/web/index.html", out o);
                bool hasHook = o.Trim() != "0" && o.IndexOf("z39ext/hook.js") >= 0;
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

                // 6. rc append
                Shell(S, "grep -c z39webd /etc/rc", out o);
                bool hasRc = o.Trim() != "0" && o.IndexOf("z39webd") >= 0;
                if (!hasRc)
                {
                    string localRc = Path.Combine(tmp, "rc");
                    if (!Pull(S, "/etc/rc", localRc, out o)) { err = "拉取 /etc/rc 失败"; return false; }
                    byte[] rb = File.ReadAllBytes(localRc);
                    string rc = Encoding.GetEncoding(28591).GetString(rb);
                    string block = "\n# penguin add for z39webd (39-port API helper for the z39ext web hook)\n" +
                        "if [ -x /usr/bin/z39webd ]; then\n" +
                        "    /usr/bin/z39webd >/tmp/z39webd.log 2>&1 &\n" +
                        "fi\n" +
                        "# penguin add end\n";
                    rc = rc + block;
                    File.WriteAllBytes(localRc, Encoding.GetEncoding(28591).GetBytes(rc));
                    if (!Push(S, localRc, "/etc/rc", out o)) { err = "写回 /etc/rc 失败: " + o; return false; }
                    Say("/etc/rc 已追加 z39webd 启动段");
                }
                else
                {
                    Say("/etc/rc 已包含 z39webd，跳过");
                }
                // always enforce the exec bit (adb push resets it to 644!)
                Shell(S, "chmod 755 /etc/rc", out o);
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
                "(sh -c 'trap \"\" HUP; /usr/bin/z39webd >/tmp/z39webd.log 2>&1 </dev/null &')\n" +
                "sleep 1\n" +
                "echo STARTED\n";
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

            // 9. restore ro mount
            Shell(S, "mount -o remount,ro /", out o);
            Say("rootfs 已恢复只读挂载");
            return true;
        }

        public bool Uninstall(out string err)
        {
            err = "";
            if (Dev == null) { err = "请先检测设备"; return false; }
            string S = Dev.Serial;
            string o;
            Shell(S, "mount -o remount,rw /", out o, 20000);
            string sh = "#!/bin/sh\n" +
                "pkill z39webd 2>/dev/null\n" +
                "killall z39webd 2>/dev/null\n" +
                "sleep 1\n" +
                "rm -f /usr/bin/z39webd\n" +
                "rm -rf /etc_ro/web/js/z39ext /etc_ro/web/subpg/z39ext\n" +
                "if [ -f /mnt/userdata/z39_bak/index.html.stock ]; then cp /mnt/userdata/z39_bak/index.html.stock /etc_ro/web/index.html; chmod 644 /etc_ro/web/index.html; fi\n" +
                "if [ -f /mnt/userdata/z39_bak/rc.stock ]; then cp /mnt/userdata/z39_bak/rc.stock /etc/rc; chmod 755 /etc/rc; fi\n" +
                "echo UNINSTALLED\n";
            if (!RunRemoteScript(S, "z39uninst.sh", sh, out o)) { err = "卸载失败: " + o; return false; }
            Shell(S, "mount -o remount,ro /", out o);
            Say("已卸载并恢复原始 index.html / rc");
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
                Shell(serial, "rm -f /tmp/" + name, out output, 8000);
                return true;
            }
            finally
            {
                try { Directory.Delete(tmp, true); } catch { }
            }
        }

        public bool Push(string serial, string local, string remote, out string output)
        {
            return Adb("-s " + serial + " push \"" + local + "\" " + remote, out output, 30000) == 0;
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

    public class MainForm : Form
    {
        TextBox txtInfo;
        TextBox txtLog;
        Button btnDetect;
        Button btnInstall;
        Button btnUninstall;
        Label lblState;
        Session session = new Session();
        bool busy = false;

        public MainForm()
        {
            this.Text = "ZX297520 Web 扩展安装器 (z39ext / z39webd)";
            this.ClientSize = new System.Drawing.Size(760, 560);
            this.MinimumSize = new System.Drawing.Size(680, 480);
            this.StartPosition = FormStartPosition.CenterScreen;
            this.Font = new System.Drawing.Font("Microsoft YaHei UI", 9f);

            Label l1 = new Label();
            l1.Text = "设备信息";
            l1.Left = 12; l1.Top = 10; l1.Width = 200;
            this.Controls.Add(l1);

            txtInfo = new TextBox();
            txtInfo.Multiline = true;
            txtInfo.ReadOnly = true;
            txtInfo.ScrollBars = ScrollBars.Vertical;
            txtInfo.Left = 12; txtInfo.Top = 32; txtInfo.Width = 736; txtInfo.Height = 96;
            txtInfo.Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right;
            this.Controls.Add(txtInfo);

            btnDetect = new Button();
            btnDetect.Text = "检测设备";
            btnDetect.Left = 12; btnDetect.Top = 138; btnDetect.Width = 110; btnDetect.Height = 30;
            btnDetect.Click += OnDetectClick;
            this.Controls.Add(btnDetect);

            btnInstall = new Button();
            btnInstall.Text = "安装 Web 扩展";
            btnInstall.Left = 132; btnInstall.Top = 138; btnInstall.Width = 130; btnInstall.Height = 30;
            btnInstall.Enabled = false;
            btnInstall.Click += OnInstallClick;
            this.Controls.Add(btnInstall);

            btnUninstall = new Button();
            btnUninstall.Text = "卸载 / 恢复";
            btnUninstall.Left = 272; btnUninstall.Top = 138; btnUninstall.Width = 110; btnUninstall.Height = 30;
            btnUninstall.Enabled = false;
            btnUninstall.Click += OnUninstallClick;
            this.Controls.Add(btnUninstall);

            lblState = new Label();
            lblState.Text = "就绪";
            lblState.Left = 400; lblState.Top = 145; lblState.Width = 400; lblState.Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right;
            this.Controls.Add(lblState);

            Label l2 = new Label();
            l2.Text = "日志";
            l2.Left = 12; l2.Top = 178; l2.Width = 200;
            this.Controls.Add(l2);

            txtLog = new TextBox();
            txtLog.Multiline = true;
            txtLog.ReadOnly = true;
            txtLog.ScrollBars = ScrollBars.Both;
            txtLog.WordWrap = false;
            txtLog.Left = 12; txtLog.Top = 200; txtLog.Width = 736; txtLog.Height = 330;
            txtLog.Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right | AnchorStyles.Bottom;
            this.Controls.Add(txtLog);
        }

        void AppendLog(string s)
        {
            if (this.InvokeRequired)
            {
                this.Invoke(new MethodInvoker(delegate { AppendLog(s); }));
                return;
            }
            txtLog.AppendText(s + "\r\n");
        }

        void SetState(string s)
        {
            if (this.InvokeRequired)
            {
                this.Invoke(new MethodInvoker(delegate { SetState(s); }));
                return;
            }
            lblState.Text = s;
        }

        void SetBusy(bool b)
        {
            if (this.InvokeRequired)
            {
                this.Invoke(new MethodInvoker(delegate { SetBusy(b); }));
                return;
            }
            busy = b;
            btnDetect.Enabled = !b;
            btnInstall.Enabled = !b && session.Dev != null;
            btnUninstall.Enabled = !b && session.Dev != null;
            Cursor = b ? Cursors.WaitCursor : Cursors.Default;
        }

        void DetectAsync(bool showLog)
        {
            if (busy) { return; }
            SetBusy(true);
            SetState("正在检测设备...");
            Thread t = new Thread(delegate()
            {
                try
                {
                    if (showLog) { AppendLog("=== 检测设备 ==="); }
                    string msg;
                    bool ok = session.Detect(out msg);
                    if (ok)
                    {
                        session.Say("检测成功");
                    }
                    else
                    {
                        session.Say("检测失败：" + msg);
                    }
                    if (showLog) { foreach (string l in session.Log) { AppendLog(l); } session.Log.Clear(); }
                    this.Invoke(new MethodInvoker(delegate
                    {
                        txtInfo.Text = ok ? msg : msg.Replace("\n", "\r\n");
                        txtInfo.Text = txtInfo.Text.Replace("\r\n", "\n").Replace("\n", "\r\n");
                        SetState(ok ? ("已连接: " + session.Dev.Serial + "  [" + session.Dev.RootFs + "]") : "未连接设备");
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
            if (MessageBox.Show("将向设备写入 z39webd 并修改 /etc_ro/web 与 /etc/rc，继续？", "安装 Web 扩展", MessageBoxButtons.OKCancel) != DialogResult.OK) { return; }
            SetBusy(true);
            SetState("正在安装...");
            Thread t = new Thread(delegate()
            {
                try
                {
                    session.Log.Clear();
                    AppendLog("=== 安装 ===");
                    string err;
                    bool ok = session.Install(out err);
                    foreach (string l in session.Log) { AppendLog(l); }
                    session.Log.Clear();
                    if (ok)
                    {
                        AppendLog("安装成功。请刷新原版 Web 页面（Ctrl+F5）查看扩展菜单。");
                        SetState("安装完成");
                    }
                    else
                    {
                        AppendLog("安装失败：" + err);
                        SetState("安装失败");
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

        void OnUninstallClick(object sender, EventArgs e)
        {
            if (busy) { return; }
            if (MessageBox.Show("将删除已安装的扩展并恢复备份的 index.html / rc，继续？", "卸载 Web 扩展", MessageBoxButtons.OKCancel) != DialogResult.OK) { return; }
            SetBusy(true);
            SetState("正在卸载...");
            Thread t = new Thread(delegate()
            {
                try
                {
                    session.Log.Clear();
                    AppendLog("=== 卸载 ===");
                    string err;
                    bool ok = session.Uninstall(out err);
                    foreach (string l in session.Log) { AppendLog(l); }
                    session.Log.Clear();
                    if (ok) { SetState("已卸载"); }
                    else { AppendLog("卸载失败：" + err); SetState("卸载失败"); }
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

        [STAThread]
        static void Main()
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new MainForm());
        }
    }
}
