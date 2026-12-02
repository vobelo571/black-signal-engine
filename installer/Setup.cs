using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.IO.Compression;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading.Tasks;
using System.Windows.Forms;

[assembly: AssemblyTitle("Black Signal Setup")]
[assembly: AssemblyVersion("0.4.0.0")]
[assembly: AssemblyFileVersion("0.4.0.0")]

namespace BlackSignalSetup
{
    internal static class SafeIO
    {
        // Windows CommandLineToArgvW/CRT quoting, not shell escaping. No cmd.exe.
        public static string QuoteWin32Arg(string value)
        {
            if (value == null || value.IndexOf('\0') >= 0) throw new ArgumentException("Invalid argument");
            StringBuilder output = new StringBuilder("\"");
            int slashes = 0;
            foreach (char c in value)
            {
                if (c == '\\') { slashes++; continue; }
                if (c == '"') { output.Append('\\', slashes * 2 + 1); output.Append('"'); }
                else { output.Append('\\', slashes); output.Append(c); }
                slashes = 0;
            }
            output.Append('\\', slashes * 2); output.Append('"');
            return output.ToString();
        }
        public static bool IsBlockingProcess(string name)
        {
            return name.Equals("ModOrganizer",StringComparison.OrdinalIgnoreCase) ||
                name.StartsWith("Anomaly",StringComparison.OrdinalIgnoreCase) ||
                name.StartsWith("BlackSignalDX",StringComparison.OrdinalIgnoreCase) ||
                name.StartsWith("BlackSignal_",StringComparison.OrdinalIgnoreCase) ||
                name.Equals("BlackSignal",StringComparison.OrdinalIgnoreCase) ||
                name.Equals("XR_3DA",StringComparison.OrdinalIgnoreCase);
        }
        public static string Arguments(params string[] values)
        {
            return String.Join(" ", Array.ConvertAll(values, QuoteWin32Arg));
        }
        public static void RejectReparseParents(string path)
        {
            DirectoryInfo parent = new DirectoryInfo(Path.GetFullPath(path));
            while (parent != null)
            {
                if (parent.Exists && (parent.Attributes & FileAttributes.ReparsePoint) != 0)
                    throw new IOException("Каталог перенаправлен ссылкой: " + parent.FullName);
                parent = parent.Parent;
            }
        }
        public static string Hash(Stream stream)
        {
            using (SHA256 sha = SHA256.Create())
                return BitConverter.ToString(sha.ComputeHash(stream)).Replace("-", "").ToLowerInvariant();
        }
        public static void VerifyPayload(Stream stream, string expected)
        {
            if (stream == null) throw new IOException("Встроенный комплект не найден.");
            if (!String.Equals(Hash(stream), expected, StringComparison.OrdinalIgnoreCase))
                throw new IOException("Контрольная сумма встроенного комплекта не совпадает. Установка остановлена.");
        }
        private static string RelativeEntry(string name)
        {
            if (String.IsNullOrEmpty(name)) throw new IOException("Пустое имя в ZIP.");
            string value = name.Replace('\\', '/');
            if (value.StartsWith("/") || value.IndexOf(':') >= 0 || value.IndexOf('\0') >= 0)
                throw new IOException("Абсолютный или недопустимый путь ZIP: " + name);
            string trimmed = value.TrimEnd('/');
            if (trimmed.Length == 0) throw new IOException("Недопустимый путь ZIP.");
            foreach (string part in trimmed.Split('/'))
            {
                if (part.Length == 0 || part == "." || part == ".." || part.EndsWith(".") || part.EndsWith(" ") ||
                    part.IndexOfAny(Path.GetInvalidFileNameChars()) >= 0 ||
                    Regex.IsMatch(part, @"^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(\.|$)", RegexOptions.IgnoreCase))
                    throw new IOException("Недопустимый путь ZIP: " + name);
            }
            return trimmed.Replace('/', Path.DirectorySeparatorChar);
        }
        public static void ExtractZip(Stream stream, string destination)
        {
            string root = Path.GetFullPath(destination).TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
            RejectReparseParents(destination);
            if (Directory.Exists(destination) || File.Exists(destination)) throw new IOException("Каталог распаковки уже существует.");
            using (ZipArchive archive = new ZipArchive(stream, ZipArchiveMode.Read, true))
            {
                if (archive.Entries.Count > 10000) throw new IOException("Слишком много файлов ZIP.");
                Dictionary<string, bool> paths = new Dictionary<string, bool>(StringComparer.OrdinalIgnoreCase);
                long total = 0;
                foreach (ZipArchiveEntry entry in archive.Entries)
                {
                    string relative = RelativeEntry(entry.FullName);
                    string full = Path.GetFullPath(Path.Combine(root, relative));
                    bool directory = entry.FullName.EndsWith("/") || entry.FullName.EndsWith("\\");
                    int unixType = (entry.ExternalAttributes >> 16) & 0xF000;
                    if (unixType == 0xA000 || (entry.ExternalAttributes & (int)FileAttributes.ReparsePoint) != 0)
                        throw new IOException("Ссылки в ZIP не разрешены.");
                    if (!full.StartsWith(root, StringComparison.OrdinalIgnoreCase) || paths.ContainsKey(full))
                        throw new IOException("Повторяющийся или внешний путь ZIP: " + entry.FullName);
                    paths.Add(full, directory);
                    total = checked(total + entry.Length);
                    if (total > 8L * 1024 * 1024 * 1024) throw new IOException("Комплект слишком велик.");
                }
                foreach (KeyValuePair<string, bool> item in paths)
                {
                    string parent = Path.GetDirectoryName(item.Key);
                    while (parent != null && parent.StartsWith(root, StringComparison.OrdinalIgnoreCase))
                    {
                        bool isDirectory;
                        if (paths.TryGetValue(parent, out isDirectory) && !isDirectory)
                            throw new IOException("Файл ZIP используется как каталог.");
                        parent = Path.GetDirectoryName(parent);
                    }
                }
                Directory.CreateDirectory(destination);
                foreach (ZipArchiveEntry entry in archive.Entries)
                {
                    string full = Path.Combine(root, RelativeEntry(entry.FullName));
                    bool directory = entry.FullName.EndsWith("/") || entry.FullName.EndsWith("\\");
                    RejectReparseParents(directory ? full : Path.GetDirectoryName(full));
                    if (directory) { Directory.CreateDirectory(full); continue; }
                    Directory.CreateDirectory(Path.GetDirectoryName(full));
                    using (Stream input = entry.Open())
                    using (FileStream output = new FileStream(full, FileMode.CreateNew, FileAccess.Write, FileShare.None))
                    { input.CopyTo(output); }
                    if (new FileInfo(full).Length != entry.Length) throw new IOException("Неполная распаковка: " + entry.FullName);
                }
            }
        }
        public static string DetectGame(string mo2)
        {
            string ini = Path.Combine(mo2, "ModOrganizer.ini");
            if (!File.Exists(ini)) return "";
            try
            {
                Match match = Regex.Match(File.ReadAllText(ini), @"(?m)^gamePath=@ByteArray\(([^\r\n]*)\)\s*$");
                return match.Success ? match.Groups[1].Value.Replace(@"\\", @"\") : "";
            }
            catch (IOException) { return ""; }
            catch (UnauthorizedAccessException) { return ""; }
        }
    }

    internal sealed class SetupForm : Form
    {
        readonly TextBox mo2 = new TextBox(), game = new TextBox(), output = new TextBox();
        readonly Button rollbackUpdate = new Button(), install = new Button(), launch = new Button(), browseMo2 = new Button(), browseGame = new Button();
        readonly Label status = new Label();
        readonly ProgressBar progress = new ProgressBar();
        readonly CheckBox light = new CheckBox(), desktopShortcut = new CheckBox();
        readonly object logLock = new object();
        bool busy, rollbackOperation;
        string launcher, logPath;
        public SetupForm(bool smoke)
        {
            using(Stream iconStream=Assembly.GetExecutingAssembly().GetManifestResourceStream("BlackSignal.Icon.ico"))
            {
                if(iconStream!=null)using(Icon icon=new Icon(iconStream,new Size(32,32)))Icon=(Icon)icon.Clone();
            }
            Text = "Black Signal — установка и обновление";
            Font = new Font("Segoe UI", 10F);
            Size = new Size(920, 766); MinimumSize = new Size(780, 676);
            StartPosition = FormStartPosition.CenterScreen;
            AutoScaleMode = AutoScaleMode.Dpi;
            TableLayoutPanel layout = new TableLayoutPanel();
            layout.Dock = DockStyle.Fill; layout.Padding = new Padding(26); layout.ColumnCount = 1; layout.RowCount = 11;
            layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
            int[] heights = {44,48,30,40,30,40,62,48,34,10};
            for (int i=0;i<heights.Length;i++) layout.RowStyles.Add(new RowStyle(SizeType.Absolute,heights[i]));
            layout.RowStyles.Add(new RowStyle(SizeType.Percent,100));
            Label title = new Label { Text="BLACK SIGNAL", Dock=DockStyle.Fill, Font=new Font("Segoe UI",21F,FontStyle.Bold), AutoSize=false };
            Label subtitle = new Label { Text="Отдельный движок для GAMMA. Обновление сохраняет ваши настройки и сохранения.\r\nОригинальная установка остаётся на месте.", Dock=DockStyle.Fill, AutoSize=false };
            layout.Controls.Add(title,0,0); layout.Controls.Add(subtitle,0,1);
            layout.Controls.Add(new Label {Text="Папка GAMMA / Mod Organizer 2", Dock=DockStyle.Fill, TextAlign=ContentAlignment.MiddleLeft},0,2);
            layout.Controls.Add(PathRow(mo2,browseMo2, delegate { Choose(mo2,true); }),0,3);
            layout.Controls.Add(new Label {Text="Папка игры Anomaly", Dock=DockStyle.Fill, TextAlign=ContentAlignment.MiddleLeft},0,4);
            layout.Controls.Add(PathRow(game,browseGame, delegate { Choose(game,false); }),0,5);
            TableLayoutPanel options = new TableLayoutPanel { Dock=DockStyle.Fill, ColumnCount=2, Margin=new Padding(0) };
            options.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100)); options.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute,140));
            options.Controls.Add(new Label {Text="Профиль: G.A.M.M.A  •  Закройте игру и MO2 перед установкой", Dock=DockStyle.Fill, TextAlign=ContentAlignment.MiddleLeft},0,0);
            light.Text="Светлая тема"; light.Dock=DockStyle.Fill;
            options.Controls.Add(light,1,0);
            options.RowCount=2; options.RowStyles.Add(new RowStyle(SizeType.Absolute,32)); options.RowStyles.Add(new RowStyle(SizeType.Absolute,30));
            desktopShortcut.Text="Создать ярлык на рабочем столе"; desktopShortcut.Checked=true; desktopShortcut.Dock=DockStyle.Fill;
            options.Controls.Add(desktopShortcut,0,1); options.SetColumnSpan(desktopShortcut,2);
            layout.Controls.Add(options,0,6);
            FlowLayoutPanel buttons = new FlowLayoutPanel {Dock=DockStyle.Fill, WrapContents=false};
            install.Text="Установить / обновить"; install.AutoSize=true; install.Height=38; install.Padding=new Padding(12,5,12,5);
            launch.Text="Запустить Black Signal"; launch.AutoSize=true; launch.Height=38; launch.Padding=new Padding(12,5,12,5); launch.Enabled=false;
            rollbackUpdate.Text="Вернуть прошлую версию"; rollbackUpdate.AutoSize=true; rollbackUpdate.Height=38; rollbackUpdate.Padding=new Padding(8,5,8,5);
            buttons.Controls.Add(install); buttons.Controls.Add(launch); buttons.Controls.Add(rollbackUpdate); layout.Controls.Add(buttons,0,7);
            status.Text="Укажите папки и нажмите «Установить»."; status.Dock=DockStyle.Fill; status.AutoEllipsis=true; status.TextAlign=ContentAlignment.MiddleLeft;
            layout.Controls.Add(status,0,8);
            progress.Dock=DockStyle.Fill; progress.Style=ProgressBarStyle.Marquee; progress.MarqueeAnimationSpeed=0; layout.Controls.Add(progress,0,9);
            output.Multiline=true; output.ReadOnly=true; output.ScrollBars=ScrollBars.Vertical; output.Dock=DockStyle.Fill; output.Font=new Font("Consolas",9F); output.WordWrap=true;
            layout.Controls.Add(output,0,10); Controls.Add(layout);
            mo2.Text=Directory.Exists(@"D:\GAMMA") ? @"D:\GAMMA" : "";
            game.Text=SafeIO.DetectGame(mo2.Text);
            if (String.IsNullOrEmpty(game.Text) && Directory.Exists(@"D:\Anomaly")) game.Text=@"D:\Anomaly";
            install.Click += async delegate { await InstallAsync(); };
            rollbackUpdate.Click += async delegate { await InstallAsync(true); };
            game.TextChanged += delegate {RefreshRollback();}; RefreshRollback();
            launch.Click += delegate {
                try { if (!String.IsNullOrEmpty(launcher) && File.Exists(launcher)) Process.Start(new ProcessStartInfo(launcher) {UseShellExecute=true}); }
                catch (Exception ex) { MessageBox.Show(this,ex.Message,"Не удалось запустить",MessageBoxButtons.OK,MessageBoxIcon.Error); }
            };
            light.CheckedChanged += delegate { Theme(this); }; Theme(this);
            FormClosing += delegate(object sender, FormClosingEventArgs e) {
                if (busy) { e.Cancel=true; status.Text="Дождитесь завершения установки. Журнал сохраняется автоматически."; }
            };
            if (smoke) { System.Windows.Forms.Timer timer=new System.Windows.Forms.Timer(); timer.Interval=6000; timer.Tick += delegate { timer.Stop(); Close(); }; Shown += delegate {timer.Start();}; }
        }
        Control PathRow(TextBox box, Button button, Action choose)
        {
            TableLayoutPanel panel = new TableLayoutPanel {Dock=DockStyle.Fill, ColumnCount=2, Margin=new Padding(0)};
            panel.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100)); panel.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute,100));
            box.Dock=DockStyle.Fill; box.Margin=new Padding(0,5,8,0);
            button.Text="Обзор…"; button.Dock=DockStyle.Fill; button.Margin=new Padding(0,0,0,4); button.Click += delegate {choose();};
            panel.Controls.Add(box,0,0);panel.Controls.Add(button,1,0); return panel;
        }
        void Choose(TextBox box, bool detect)
        {
            using (FolderBrowserDialog dialog=new FolderBrowserDialog())
            {
                dialog.Description=detect ? "Папка с ModOrganizer.exe" : "Корневая папка Anomaly";
                dialog.ShowNewFolderButton=false;
                if (Directory.Exists(box.Text)) dialog.SelectedPath=box.Text;
                if (dialog.ShowDialog(this)==DialogResult.OK) { box.Text=dialog.SelectedPath; if(detect) {string found=SafeIO.DetectGame(box.Text);if(found.Length>0)game.Text=found;} }
            }
        }
        void Theme(Control control)
        {
            bool high=SystemInformation.HighContrast;
            Color back=high ? SystemColors.Control : (light.Checked ? Color.FromArgb(245,247,250) : Color.FromArgb(26,31,39));
            Color fore=high ? SystemColors.ControlText : (light.Checked ? Color.FromArgb(25,34,45) : Color.FromArgb(235,240,246));
            control.BackColor=back; control.ForeColor=fore;
            if(control is TextBox)control.BackColor=high ? SystemColors.Window : (light.Checked ? Color.White : Color.FromArgb(16,21,28));
            foreach(Control child in control.Controls)Theme(child);
            Button b=control as Button;
            if(b!=null){b.FlatStyle=FlatStyle.Flat;b.FlatAppearance.BorderColor=high ? SystemColors.WindowText : Color.FromArgb(115,142,163);}
        }
        void Log(string text)
        {
            lock(logLock)
            {
                try { if(logPath!=null)File.AppendAllText(logPath,text+Environment.NewLine,new UTF8Encoding(false)); }
                catch(IOException ex) {text += " [Ошибка записи журнала: "+ex.Message+"]";}
                catch(UnauthorizedAccessException ex) {text += " [Нет доступа к журналу: "+ex.Message+"]";}
            }
            if(IsDisposed)return;
            BeginInvoke((Action)delegate {
                if(output.TextLength>160000)output.Text=output.Text.Substring(output.TextLength-100000);
                output.AppendText(text+Environment.NewLine);
            });
        }
        void RefreshRollback()
        {
            rollbackUpdate.Enabled=!busy && File.Exists(Path.Combine(game.Text,"bin-blacksignal","update-transaction.json"));
        }
        async Task InstallAsync(bool rollback=false)
        {
            string mo2Root, gameRoot;
            try
            {
                mo2Root=Path.GetFullPath(mo2.Text.Trim()); gameRoot=Path.GetFullPath(game.Text.Trim());
                foreach(Process active in Process.GetProcesses())
                {
                    using(active)
                    {
                        string name;
                        try {name=active.ProcessName;} catch(InvalidOperationException){continue;}
                        if(SafeIO.IsBlockingProcess(name))
                            throw new IOException("Закройте игру и Mod Organizer 2 перед установкой. Найден процесс: "+name);
                    }
                }
                if(!File.Exists(Path.Combine(mo2Root,"ModOrganizer.exe")))throw new IOException("В папке GAMMA не найден ModOrganizer.exe.");
                if(!File.Exists(Path.Combine(mo2Root,"profiles","G.A.M.M.A","modlist.txt")))throw new IOException("Не найден профиль G.A.M.M.A.");
                if(!Directory.Exists(Path.Combine(gameRoot,"gamedata")) && !Directory.Exists(Path.Combine(gameRoot,"db")))throw new IOException("Укажите корневую папку Anomaly (с db или gamedata).");
            }
            catch(Exception ex){status.Text=ex.Message;MessageBox.Show(this,ex.Message,"Проверьте папки",MessageBoxButtons.OK,MessageBoxIcon.Warning);return;}
            rollbackOperation=rollback;
            bool createShortcut=desktopShortcut.Checked; // Capture on UI thread before Task.Run.
            desktopShortcut.Enabled=false;
            busy=true; rollbackUpdate.Enabled=false; install.Enabled=false;launch.Enabled=false;mo2.Enabled=false;game.Enabled=false;browseMo2.Enabled=false;browseGame.Enabled=false;
            progress.MarqueeAnimationSpeed=30;status.Text="Проверка комплекта и установка…";output.Clear();launcher=null;
            try
            {
                string result=await Task.Run(delegate {return RunBackend(mo2Root,gameRoot,createShortcut);});
                launcher=result;launch.Enabled=true;status.Text="Готово. Установка проверена. Можно запустить Black Signal.";
            }
            catch(Exception ex)
            {
                status.Text="Установка не завершена. Проверьте журнал ниже.";
                Log("ОШИБКА: "+ex.Message);
                if(logPath!=null)Log("Журнал сохранён: "+logPath);
                MessageBox.Show(this,ex.Message+(logPath==null ? "" : "\r\n\r\nЖурнал: "+logPath),"Установка остановлена",MessageBoxButtons.OK,MessageBoxIcon.Error);
            }
            finally {busy=false;desktopShortcut.Enabled=true;install.Enabled=true;mo2.Enabled=true;game.Enabled=true;browseMo2.Enabled=true;browseGame.Enabled=true;progress.MarqueeAnimationSpeed=0;RefreshRollback();}
        }
        string RunBackend(string mo2Root,string gameRoot,bool createShortcut)
        {
            string parent=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"BlackSignalEngine","setup");
            SafeIO.RejectReparseParents(parent);
            string work=Path.Combine(parent,Guid.NewGuid().ToString("N"));
            if(Directory.Exists(work))throw new IOException("Каталог сеанса уже существует.");
            Directory.CreateDirectory(work);logPath=Path.Combine(work,"setup.log");
            Log("Black Signal — начало операции");Log("GAMMA: "+mo2Root);Log("Anomaly: "+gameRoot);
            Assembly assembly=Assembly.GetExecutingAssembly();
            using(Stream input=assembly.GetManifestResourceStream("BlackSignal.Payload.zip"))SafeIO.VerifyPayload(input,BuildInfo.PayloadSha256);
            string payload=Path.Combine(work,"payload");
            using(Stream input=assembly.GetManifestResourceStream("BlackSignal.Payload.zip"))SafeIO.ExtractZip(input,payload);
            string script=Path.Combine(payload,"Install-Engine.ps1");
            if(!File.Exists(script))throw new IOException("В комплекте отсутствует Install-Engine.ps1.");
            string powershell=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.System),@"WindowsPowerShell\v1.0\powershell.exe");
            string expectedLauncher=Path.GetFullPath(Path.Combine(gameRoot,"bin-blacksignal","Launch-BlackSignal.cmd"));
            string success=null;
            List<string> backendArguments=new List<string>(new[]{"-NoProfile","-NonInteractive","-ExecutionPolicy","Bypass","-File",script,"-Mode",rollbackOperation ? "RollbackUpdate" : "Auto","-PackagePath",payload,"-GameRoot",gameRoot,"-MO2Root",mo2Root});
            if(!createShortcut)backendArguments.Add("-NoDesktopShortcut");
            ProcessStartInfo start=new ProcessStartInfo(powershell,SafeIO.Arguments(backendArguments.ToArray()));
            // Windows PowerShell must construct its own module search paths. A GUI
            // launched from pwsh can otherwise inherit PS7 modules incompatible with PS5.
            start.EnvironmentVariables.Remove("PSModulePath");
            start.EnvironmentVariables.Remove("PSModuleAnalysisCachePath");
            start.UseShellExecute=false;start.CreateNoWindow=true;start.WindowStyle=ProcessWindowStyle.Hidden;start.WorkingDirectory=payload;
            start.RedirectStandardOutput=true;start.RedirectStandardError=true;start.StandardOutputEncoding=Encoding.UTF8;start.StandardErrorEncoding=Encoding.UTF8;
            using(Process process=new Process())
            {
                process.StartInfo=start;
                process.OutputDataReceived += delegate(object sender,DataReceivedEventArgs e) {
                    if(e.Data==null)return;Log(e.Data);
                    const string marker="BS_SETUP_SUCCESS launcher=";
                    if(e.Data.StartsWith(marker,StringComparison.Ordinal)) {lock(logLock){success=e.Data.Substring(marker.Length).Trim();}}
                };
                process.ErrorDataReceived += delegate(object sender,DataReceivedEventArgs e) {if(e.Data!=null)Log(e.Data);};
                process.Start();process.BeginOutputReadLine();process.BeginErrorReadLine();process.WaitForExit();
                if(process.ExitCode!=0)throw new IOException("Проверки установщика не пройдены (код "+process.ExitCode+"). Закройте игру и MO2; подробности — в журнале.");
            }
            if(success==null || !String.Equals(Path.GetFullPath(success),expectedLauncher,StringComparison.OrdinalIgnoreCase) || !File.Exists(expectedLauncher))
                throw new IOException("Backend не подтвердил проверенную установку и файл запуска. Автозапуск отключён.");
            Log("Установка подтверждена. Журнал: "+logPath);
            return expectedLauncher;
        }
    }

    internal static class SelfTests
    {
        [DllImport("shell32.dll",SetLastError=true,CharSet=CharSet.Unicode)] static extern IntPtr CommandLineToArgvW(string commandLine,out int count);
        [DllImport("kernel32.dll")] static extern IntPtr LocalFree(IntPtr pointer);
        static void Assert(bool value,string name){if(!value)throw new Exception("Self-test: "+name);}
        static MemoryStream Zip(params string[] names)
        {
            MemoryStream stream=new MemoryStream();
            using(ZipArchive zip=new ZipArchive(stream,ZipArchiveMode.Create,true))foreach(string name in names){using(StreamWriter writer=new StreamWriter(zip.CreateEntry(name).Open()))writer.Write("test");}
            stream.Position=0;return stream;
        }
        public static string Run()
        {
            foreach(string blocked in new[]{"BlackSignalDX11AVX","BlackSignal_candidate","BlackSignal_baseline","AnomalyDX11AVX","XR_3DA","ModOrganizer"})
                Assert(SafeIO.IsBlockingProcess(blocked),"blocked process "+blocked);
            foreach(string allowed in new[]{"BlackSignal-Setup-0.4","BlackSignal-Setup-SYNTAX-ONLY","explorer","powershell"})
                Assert(!SafeIO.IsBlockingProcess(allowed),"allowed process "+allowed);
            string[] values={"", "plain", "space path", @"D:\GAMMA\", "кириллица и пробелы", "embedded\"quote", "a\\\\\"b", "%PATH% & $(whoami)"};
            int count;IntPtr argv=CommandLineToArgvW("setup.exe "+SafeIO.Arguments(values),out count);
            try {Assert(count==values.Length+1,"argument count");for(int i=0;i<values.Length;i++)Assert(Marshal.PtrToStringUni(Marshal.ReadIntPtr(argv,(i+1)*IntPtr.Size))==values[i],"argument roundtrip "+i);}
            finally {LocalFree(argv);}
            string root=Path.Combine(Path.GetTempPath(),"BlackSignalSetup-selftest-"+Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(root);
            using(MemoryStream zip=Zip("nested/тест file.txt"))SafeIO.ExtractZip(zip,Path.Combine(root,"valid"));
            Assert(File.Exists(Path.Combine(root,"valid","nested","тест file.txt")),"valid extraction");
            string[][] invalid={new[]{"../escape.txt"},new[]{"/absolute.txt"},new[]{@"C:\absolute.txt"},new[]{"a.txt","A.txt"},new[]{"a","a/b"},new[]{"NUL.txt"},new[]{"trailing./x"}};
            for(int i=0;i<invalid.Length;i++)
            {
                bool rejected=false;string dest=Path.Combine(root,"invalid"+i);
                try{using(MemoryStream zip=Zip(invalid[i]))SafeIO.ExtractZip(zip,dest);}catch(IOException){rejected=true;}
                Assert(rejected && !Directory.Exists(dest),"ZIP rejected before writes "+i);
            }
            using(MemoryStream stream=new MemoryStream(new byte[]{1,2,3})) {bool rejected=false;try{SafeIO.VerifyPayload(stream,new string('0',64));}catch(IOException){rejected=true;}Assert(rejected,"hash mismatch");}
            return "PASS: engine/installer process classification; Win32 Unicode argument roundtrips; safe ZIP extraction; 7 malicious ZIP paths; payload hash rejection. Fixtures: "+root;
        }
    }
    internal static class Program
    {
        [STAThread] static int Main(string[] args)
        {
            if(Array.IndexOf(args,"--self-test")>=0)
            {
                string report=null;foreach(string arg in args)if(arg.StartsWith("--report=",StringComparison.Ordinal))report=arg.Substring(9);
                try{string result=SelfTests.Run();if(report!=null)File.WriteAllText(report,result,new UTF8Encoding(false));Console.WriteLine(result);return 0;}
                catch(Exception ex){if(report!=null)File.WriteAllText(report,ex.ToString(),new UTF8Encoding(false));return 1;}
            }
            Application.EnableVisualStyles();Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new SetupForm(Array.IndexOf(args,"--smoke-ui")>=0));return 0;
        }
    }
}
