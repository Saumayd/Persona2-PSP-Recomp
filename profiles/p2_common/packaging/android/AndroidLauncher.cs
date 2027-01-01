using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Reflection;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;

[assembly: AssemblyTitle("Persona 2 PSP Android Recompiler")]
[assembly: AssemblyDescription("Open-source Windows launcher that builds ARM64 Android APKs of Persona 2 (PSP) from user-supplied ISO dumps.")]
[assembly: AssemblyCompany("Persona2-PSP-Recomp Contributors")]
[assembly: AssemblyProduct("Persona 2 PSP Android Recompiler")]
[assembly: AssemblyCopyright("MIT License - Persona2-PSP-Recomp Contributors")]
[assembly: AssemblyVersion("1.2.4.0")]
[assembly: AssemblyFileVersion("1.2.4.0")]

internal sealed class AndroidLauncher : Form
{
    private static readonly string Package = AppDomain.CurrentDomain.BaseDirectory;
    private static readonly string Source = Path.Combine(Package, "source");
    private static readonly string Inspector = Path.Combine(Package, "DiscInspector.exe");
    private static readonly string Bootstrap = Path.Combine(Source, "profiles/p2_common/packaging/android/android_bootstrap.ps1");
    private static readonly string Work = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Persona2Recompiler");
    private static readonly Color Background = Color.FromArgb(20, 24, 33);
    private static readonly Color PanelColor = Color.FromArgb(32, 39, 53);
    private static readonly Color CardEnabled = Color.FromArgb(38, 46, 62);
    private static readonly Color CardDisabled = Color.FromArgb(26, 31, 43);
    private static readonly Color Foreground = Color.FromArgb(240, 242, 248);
    private static readonly Color Secondary = Color.FromArgb(184, 195, 212);
    private static readonly Color Muted = Color.FromArgb(142, 154, 174);
    private static readonly Color Accent = Color.FromArgb(233, 191, 117);

    private sealed class PatchOption
    {
        public string Key;
        public string Description;
        public string Supported;
        public bool Compatible;
        public Panel Card;
        public CheckBox Check;
        public Label Title;
        public Label Detail;
    }

    private readonly TextBox dump = new TextBox();
    private readonly TextBox saves = new TextBox();
    private readonly TextBox sdkBox = new TextBox();
    private string decryptScript = "";
    private string decryptPython = "";
    private string psxBin = "";
    private readonly TextBox log = new TextBox();
    private readonly Label status = new Label();
    private readonly Label patchHint = new Label();
    private readonly FlowLayoutPanel choices = new FlowLayoutPanel();
    private readonly ProgressBar progress = new ProgressBar();
    private readonly Button build = new Button();
    private readonly Button deploy = new Button();
    private readonly Button folder = new Button();
    private readonly CheckBox installUsb = new CheckBox();
    private readonly CheckBox optimizeRelease = new CheckBox();
    private readonly Font patchTitleFont;
    private readonly Font patchDetailFont;
    private readonly List<Button> inputButtons = new List<Button>();
    private readonly List<PatchOption> patches = new List<PatchOption>();
    private string profile = "";
    private string disc = "";
    private Process worker;
    private StreamWriter buildLog;
    private bool deployingOnly;

    [STAThread]
    private static int Main(string[] args)
    {
        if (args.Length == 1 && args[0] == "--check")
        {
            try
            {
                foreach (string image in new[] { "p2is", "p2ep" })
                    using (Image.FromFile(CoverPath(image))) { }
                return File.Exists(Inspector) && File.Exists(Bootstrap) ? 0 : 1;
            }
            catch (Exception) { return 1; }
        }
        if (args.Length == 2 && args[0] == "--inspect-iso")
        {
            string result;
            bool recognized = Inspect(args[1], out result);
            Console.Write(result);
            return recognized ? 0 : 1;
        }
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        bool acquired;
        using (var single = new Mutex(true, @"Local\Persona2AndroidRecompilerSetup", out acquired))
        {
            if (!acquired)
            {
                MessageBox.Show("The Persona 2 Android Recompiler is already open.", "Persona 2 Android Recompiler");
                return 1;
            }
            Application.Run(new AndroidLauncher(args.Length == 1 && args[0] == "--smoke-ui"));
            return 0;
        }
    }

    private AndroidLauncher(bool smoke)
    {
        Text = "Persona 2 PSP Android Recompiler  •  v1.2.4";
        if (File.Exists(Inspector)) Icon = Icon.ExtractAssociatedIcon(Inspector);
        BackColor = Background;
        ForeColor = Foreground;
        Font = new Font("Segoe UI", 10);
        patchTitleFont = new Font(Font, FontStyle.Bold);
        patchDetailFont = new Font(Font.FontFamily, 9f);
        StartPosition = FormStartPosition.CenterScreen;
        MinimumSize = new Size(860, 820);
        ClientSize = new Size(960, 840);
        AutoScaleMode = AutoScaleMode.Dpi;

        var root = new TableLayoutPanel { Dock = DockStyle.Fill, Padding = new Padding(25), ColumnCount = 2, RowCount = 2 };
        root.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 255));
        root.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        root.RowStyles.Add(new RowStyle(SizeType.Absolute, 82));
        root.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
        Controls.Add(root);

        var header = new Panel { Dock = DockStyle.Fill };
        header.Controls.Add(Title("Persona 2 Android Recompiler", 27, Foreground, 0, 0, 760));
        header.Controls.Add(Title("Build an ARM64 Android APK from your Persona 2 PSP disc.", 11, Secondary, 0, 51, 760));
        root.Controls.Add(header, 0, 0);
        root.SetColumnSpan(header, 2);

        var art = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, WrapContents = false };
        AddCover(art, "p2is", "Innocent Sin");
        AddCover(art, "p2ep", "Eternal Punishment");
        root.Controls.Add(art, 0, 1);

        var form = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 1 };
        form.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        root.Controls.Add(form, 1, 1);

        AddPicker(form, "PSP game dump", dump, "Choose ISO", ChooseDump);
        AddPicker(form, "PSP saves or memory stick (optional)", saves, "Choose folder", ChooseSaves);
        AddPicker(form, "Android SDK folder (optional - auto-detected or downloaded)", sdkBox, "Choose SDK", ChooseSdk);

        var toolsRow = new FlowLayoutPanel { Dock = DockStyle.Top, Height = 38, Margin = new Padding(0, 2, 0, 2) };
        var clearSaves = new Button();
        ConfigureButton(clearSaves, "Clear saves", 112, false);
        clearSaves.Margin = new Padding(0, 0, 10, 0);
        clearSaves.Click += delegate { saves.Clear(); };
        inputButtons.Add(clearSaves);
        var decryptor = new Button();
        ConfigureButton(decryptor, "Decryptor: pspdecrypt (default)", 300, false);
        decryptor.Margin = new Padding(0);
        var decryptOptions = new ContextMenuStrip();
        decryptOptions.Items.Add("Use pspdecrypt (default)", null, delegate {
            decryptScript = "";
            decryptPython = "";
            decryptor.Text = "Decryptor: pspdecrypt (default)";
        });
        decryptOptions.Items.Add("Use a trusted local Python script...", null, delegate {
            using (var script = new OpenFileDialog { Filter = "Python script (*.py)|*.py", Title = "Select your trusted local decryptor script" })
            using (var python = new OpenFileDialog { Filter = "Python interpreter (python.exe;python3.exe)|python.exe;python3.exe",
                                                     Title = "Select Python with the script's dependencies installed" })
            {
                if (script.ShowDialog(this) != DialogResult.OK || python.ShowDialog(this) != DialogResult.OK) return;
                decryptScript = script.FileName;
                decryptPython = python.FileName;
                decryptor.Text = "Decryptor: " + Path.GetFileName(decryptScript);
            }
        });
        decryptor.Click += delegate { decryptOptions.Show(decryptor, 0, decryptor.Height); };
        inputButtons.Add(decryptor);
        toolsRow.Controls.Add(clearSaves);
        toolsRow.Controls.Add(decryptor);
        form.Controls.Add(toolsRow);

        form.Controls.Add(new Label { Text = "Optional patches", AutoSize = true, Font = new Font(Font, FontStyle.Bold), Margin = new Padding(0, 4, 0, 0) });
        patchHint.AutoSize = true;
        patchHint.Dock = DockStyle.Top;
        patchHint.ForeColor = Secondary;
        patchHint.Font = patchDetailFont;
        patchHint.Margin = new Padding(0, 0, 0, 4);
        form.Controls.Add(patchHint);
        choices.Dock = DockStyle.Top;
        choices.Height = 205;
        choices.BackColor = PanelColor;
        choices.Padding = new Padding(6);
        choices.AutoScroll = true;
        choices.FlowDirection = FlowDirection.TopDown;
        choices.WrapContents = false;
        choices.ClientSizeChanged += delegate { LayoutPatchCards(); };
        AddPatch(choices, "french", "French translation (v1.2.1)", "ULES01557",
            "Translates the game into French (Grimoire du C\u0153ur). Build separately from Climax Theatre.");
        AddPatch(choices, "uncensored", "Uncensored (JP PS1 BIN)", "ULUS10584",
            "Restores censored dialogue, labels, symbols and one portrait from your Japanese PS1 disc (SLPS-02100).");
        AddPatch(choices, "undub", "Japanese voices (undub)", "ULUS10584",
            "Replaces English voice acting with the original Japanese audio.");
        AddPatch(choices, "theatre", "Climax Theatre", "ULUS10584|ULES01557",
            "Enables the Climax Theatre DLC quests (supply NPJH50329 quest files for Imported Films). Build separately from French.");
        AddPatch(choices, "is-hd", "HD interface", "ULUS10584|ULES01557",
            "Installs Karasu's GameBanana HD UI texture pack. Adds the French add-on when French translation is checked.");
        AddPatch(choices, "portraits", "Upscaled portraits", "ULUS10584",
            "Installs HD UI Portrait Edits over the HD interface pack (enables HD interface automatically).");
        AddPatch(choices, "is-prompts", "Xbox button prompts", "ULUS10584",
            "Replaces PSP button icons with Xbox glyphs (select PSP Original prompt style in-game to display them).");
        AddPatch(choices, "english", "English translation", "NPJH50581",
            "Applies the fan English translation patch to a clean Japanese Eternal Punishment ISO.");
        AddPatch(choices, "ep-hd", "PPSSPP HD textures", "p2ep",
            "Installs the community UI Upscale v0.50 texture pack for Eternal Punishment.");
        AddPatch(choices, "ep-prompts", "Xbox button prompts", "p2ep",
            "Replaces PSP button icons with Xbox glyphs (select PSP Original prompt style in-game to display them).");
        AddPatch(choices, "ep-opening", "Restored opening", "p2ep",
            "Installs the HD opening movie patch for Eternal Punishment.");
        AddPatch(choices, "autosave", "Auto-Save & Quick-Resume", "p2is|p2ep",
            "Enables periodic auto-saves, quick-save and quick-load on Android.");
        form.Controls.Add(choices);

        var optionsPanel = new FlowLayoutPanel { Dock = DockStyle.Top, Height = 54, Padding = new Padding(0, 6, 0, 2) };
        installUsb.Text = "Install APK and game files to phone via USB (ADB) after build";
        installUsb.AutoSize = true;
        installUsb.ForeColor = Foreground;
        optimizeRelease.Text = "Full ARM64 optimization (-O2, recommended for smooth mobile FPS)";
        optimizeRelease.AutoSize = true;
        optimizeRelease.Checked = true;
        optimizeRelease.ForeColor = Foreground;
        optionsPanel.Controls.Add(optimizeRelease);
        optionsPanel.Controls.Add(installUsb);
        form.Controls.Add(optionsPanel);

        var actions = new FlowLayoutPanel { Dock = DockStyle.Top, Height = 50, Padding = new Padding(0, 4, 0, 1) };
        ConfigureButton(build, "Build Android APK", 160, true);
        ConfigureButton(deploy, "Install last build (USB)", 185, false);
        ConfigureButton(folder, "Open APK folder", 150, false);
        actions.Controls.AddRange(new Control[] { build, deploy, folder });
        build.Click += StartBuild;
        deploy.Click += StartDeployOnly;
        folder.Click += delegate {
            if (worker == null) OpenLastBuildFolder();
            else CancelBuild();
        };
        build.EnabledChanged += delegate {
            folder.Text = worker == null ? "Open APK folder" : "Cancel build";
        };
        form.Controls.Add(actions);

        status.Dock = DockStyle.Top;
        status.Height = 28;
        status.Text = "Choose a PSP ISO to build an Android APK.";
        form.Controls.Add(status);
        progress.Dock = DockStyle.Top;
        progress.Height = 8;
        form.Controls.Add(progress);

        log.Multiline = true;
        log.ReadOnly = true;
        log.ScrollBars = ScrollBars.Vertical;
        log.Font = new Font("Consolas", 9);
        log.BackColor = PanelColor;
        log.ForeColor = Secondary;
        log.BorderStyle = BorderStyle.None;
        log.Height = 76;
        log.Margin = new Padding(0, 8, 0, 0);
        log.Dock = DockStyle.Top;
        form.Controls.Add(log);

        RefreshState();
        FormClosing += delegate(object sender, FormClosingEventArgs e)
        {
            if (worker == null) return;
            e.Cancel = true;
            status.Text = "The build is still running. Use Cancel build to stop it.";
        };
        if (smoke)
        {
            var timer = new System.Windows.Forms.Timer { Interval = 700 };
            timer.Tick += delegate { timer.Stop(); timer.Dispose(); Close(); };
            Shown += delegate { timer.Start(); };
        }
    }

    private static Label Title(string text, int size, Color color, int x, int y, int width)
    {
        return new Label { Text = text, Font = new Font("Segoe UI", size), ForeColor = color, Left = x, Top = y, Width = width, Height = 47 };
    }

    private static string CoverPath(string name)
    {
        return Path.Combine(Source, "docs", "images", name + "_cover.jpg");
    }

    private static void AddCover(FlowLayoutPanel art, string name, string caption)
    {
        var card = new Panel { Width = 229, Height = 270, BackColor = PanelColor, Margin = new Padding(0, 0, 0, 12) };
        var image = new PictureBox { Left = 8, Top = 8, Width = 213, Height = 220, SizeMode = PictureBoxSizeMode.Zoom };
        try { image.Image = Image.FromFile(CoverPath(name)); }
        catch (FileNotFoundException) { image.BackColor = Background; }
        card.Controls.Add(image);
        card.Controls.Add(Title(caption, 12, Foreground, 10, 236, 210));
        art.Controls.Add(card);
    }

    private static void ConfigureButton(Button button, string text, int width, bool primary)
    {
        button.Text = text;
        button.Width = width;
        button.Height = 34;
        button.BackColor = primary ? Accent : PanelColor;
        button.ForeColor = primary ? Background : Foreground;
        button.FlatStyle = FlatStyle.Flat;
        button.FlatAppearance.BorderSize = 0;
    }

    private void AddPicker(TableLayoutPanel form, string label, TextBox field, string action, EventHandler choose)
    {
        form.Controls.Add(new Label { Text = label, AutoSize = true, Font = new Font(Font, FontStyle.Bold) });
        var line = new TableLayoutPanel { Dock = DockStyle.Top, ColumnCount = 2, Height = 40, Margin = new Padding(0) };
        line.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        line.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 135));
        field.Dock = DockStyle.Fill;
        field.ReadOnly = true;
        field.BackColor = PanelColor;
        field.ForeColor = Foreground;
        field.BorderStyle = BorderStyle.FixedSingle;
        field.Margin = new Padding(0, 4, 9, 0);
        line.Controls.Add(field, 0, 0);
        var button = new Button();
        ConfigureButton(button, action, 128, false);
        button.Click += choose;
        inputButtons.Add(button);
        line.Controls.Add(button, 1, 0);
        form.Controls.Add(line);
    }

    private static string RequirementText(string supported)
    {
        string[] tags = supported.Split('|');
        var parts = new List<string>();
        foreach (string tag in tags)
        {
            if (tag == "ULUS10584") parts.Add("USA Innocent Sin (ULUS-10584)");
            else if (tag == "ULES01557") parts.Add("Europe Innocent Sin (ULES-01557)");
            else if (tag == "NPJH50581") parts.Add("Japan Eternal Punishment (NPJH-50581)");
            else if (tag == "p2is") parts.Add("Innocent Sin");
            else if (tag == "p2ep") parts.Add("Eternal Punishment");
            else parts.Add(tag);
        }
        return "Requires: " + string.Join(" or ", parts.ToArray());
    }

    private void AddPatch(FlowLayoutPanel panel, string key, string label, string supported, string description)
    {
        var card = new Panel { BackColor = CardDisabled, Margin = new Padding(0, 0, 0, 4), Padding = new Padding(8, 5, 8, 5) };
        var check = new CheckBox { Name = key, Text = "", Width = 18, Height = 20, Left = 8, Top = 6, BackColor = CardDisabled };
        var title = new Label {
            Text = label, AutoSize = true, Left = 28, Top = 6, UseMnemonic = false,
            Font = patchTitleFont, ForeColor = Muted, BackColor = CardDisabled
        };
        var detail = new Label {
            Text = description, Left = 28, Top = 26, Height = 26, UseMnemonic = false,
            Font = patchDetailFont, ForeColor = Muted, BackColor = CardDisabled
        };
        var option = new PatchOption {
            Key = key, Description = description, Supported = supported, Compatible = false,
            Card = card, Check = check, Title = title, Detail = detail
        };
        if (key == "uncensored")
        {
            check.CheckedChanged += delegate {
                psxBin = "";
                if (!check.Checked) return;
                using (var dialog = new OpenFileDialog {
                    Title = "Choose the original Japanese Innocent Sin PS1 BIN (SLPS-02100)",
                    Filter = "PS1 raw disc image (*.bin)|*.bin" })
                {
                    if (dialog.ShowDialog(this) == DialogResult.OK) psxBin = dialog.FileName;
                    else check.Checked = false;
                }
            };
        }
        if (key == "french" || key == "theatre")
        {
            check.CheckedChanged += delegate {
                if (!check.Checked) return;
                string conflicting = key == "french" ? "theatre" : "french";
                foreach (PatchOption other in patches)
                    if (other.Key == conflicting) other.Check.Checked = false;
            };
        }
        if (key == "portraits")
        {
            check.CheckedChanged += delegate {
                if (!check.Checked) return;
                foreach (PatchOption other in patches)
                    if (other.Key == "is-hd" && other.Compatible) other.Check.Checked = true;
            };
        }
        card.Controls.Add(check);
        card.Controls.Add(title);
        card.Controls.Add(detail);
        patches.Add(option);
        panel.Controls.Add(card);
    }

    private void LayoutPatchCards()
    {
        int cardWidth = Math.Max(320, choices.ClientSize.Width - choices.Padding.Horizontal - SystemInformation.VerticalScrollBarWidth - 6);
        foreach (PatchOption option in patches)
        {
            option.Card.Width = cardWidth;
            int detailWidth = Math.Max(200, cardWidth - 36);
            option.Detail.Width = detailWidth;
            Size measured = TextRenderer.MeasureText(option.Detail.Text, patchDetailFont, new Size(detailWidth, 0), TextFormatFlags.WordBreak);
            option.Detail.Height = Math.Max(18, measured.Height + 2);
            option.Card.Height = option.Detail.Top + option.Detail.Height + 6;
        }
    }

    private void RefreshState()
    {
        bool idle = worker == null;
        if (profile == "")
            patchHint.Text = "Select a PSP ISO to enable compatible patches. Incompatible options stay visible below.";
        else
            patchHint.Text = "Showing all patches for " + (profile == "p2is" ? "Innocent Sin" : "Eternal Punishment") + " (" + disc + "). Greyed-out options require a different ISO edition.";
        foreach (PatchOption option in patches)
        {
            string[] tags = option.Supported.Split('|');
            option.Compatible = profile != "" && (Array.IndexOf(tags, disc) >= 0 || Array.IndexOf(tags, profile) >= 0);
            if (!option.Compatible)
            {
                option.Check.Checked = false;
                if (option.Key == "uncensored") psxBin = "";
            }
            Color bg = option.Compatible ? CardEnabled : CardDisabled;
            option.Card.BackColor = bg;
            option.Check.BackColor = bg;
            option.Check.Enabled = idle && option.Compatible;
            option.Title.BackColor = bg;
            option.Title.ForeColor = option.Compatible ? Foreground : Muted;
            option.Detail.BackColor = bg;
            option.Detail.ForeColor = option.Compatible ? Secondary : Muted;
            option.Detail.Text = option.Compatible ? option.Description : option.Description + " (" + RequirementText(option.Supported) + ")";
        }
        LayoutPatchCards();
        installUsb.Enabled = idle;
        optimizeRelease.Enabled = idle;
        build.Enabled = profile != "" && idle;
        bool hasLast = LastApk() != null;
        deploy.Enabled = idle && hasLast;
        folder.Enabled = !idle || hasLast;
    }

    private void ChooseDump(object sender, EventArgs e)
    {
        using (var dialog = new OpenFileDialog { Filter = "PSP disc image (*.iso)|*.iso", Title = "Choose your PSP game dump" })
        {
            if (dialog.ShowDialog(this) != DialogResult.OK) return;
            dump.Text = dialog.FileName;
        }
        string result;
        profile = "";
        disc = "";
        foreach (PatchOption option in patches) option.Check.Checked = false;
        if (Inspect(dump.Text, out result))
        {
            disc = Regex.Match(result, @"disc_id=([A-Z0-9]+)").Groups[1].Value;
            profile = Regex.Match(result, @"profile=(p2is|p2ep)").Groups[1].Value;
            status.Text = (profile == "p2is" ? "Innocent Sin" : "Eternal Punishment") + "  /  " + disc;
            foreach (PatchOption option in patches) if (option.Key == "autosave") option.Check.Checked = true;
        }
        else status.Text = "This ISO could not be recognized as a supported Persona 2 disc.";
        log.Text = result.Trim();
        progress.Value = 0;
        RefreshState();
    }

    private void ChooseSaves(object sender, EventArgs e)
    {
        using (var dialog = new FolderBrowserDialog { Description = "Choose a PSP memory-stick copy, SAVEDATA folder or save slot.", ShowNewFolderButton = false })
        {
            if (dialog.ShowDialog(this) == DialogResult.OK) saves.Text = dialog.SelectedPath;
        }
    }

    private void ChooseSdk(object sender, EventArgs e)
    {
        using (var dialog = new FolderBrowserDialog { Description = "Choose an Android SDK directory containing ndk, platforms, and build-tools.", ShowNewFolderButton = false })
        {
            if (dialog.ShowDialog(this) == DialogResult.OK) sdkBox.Text = dialog.SelectedPath;
        }
    }

    private static string Quote(string argument)
    {
        return "\"" + Regex.Replace(argument, @"(\\*)""|(\\+)$", match =>
            match.Groups[1].Success ? match.Groups[1].Value + match.Groups[1].Value + "\\\"" : match.Value + match.Value) + "\"";
    }

    private static ProcessStartInfo Command(string program, string arguments)
    {
        return new ProcessStartInfo(program, arguments) {
            UseShellExecute = false, CreateNoWindow = true,
            RedirectStandardOutput = true, RedirectStandardError = true,
            StandardOutputEncoding = Encoding.UTF8, StandardErrorEncoding = Encoding.UTF8
        };
    }

    private static bool Inspect(string path, out string result)
    {
        try
        {
            using (Process inspector = Process.Start(Command(Inspector, "--inspect-iso " + Quote(path))))
            {
                result = inspector.StandardOutput.ReadToEnd();
                result = Regex.Replace(result, @"\bdisc_id=([A-Z0-9]+)-([0-9]+)\b", "disc_id=$1$2");
                inspector.WaitForExit();
                return inspector.ExitCode == 0 && result.StartsWith("valid=1", StringComparison.Ordinal);
            }
        }
        catch (Exception exc) { result = exc.Message; return false; }
    }

    private void StartBuild(object sender, EventArgs e)
    {
        var selected = new List<string>();
        foreach (PatchOption option in patches)
            if (option.Compatible && option.Check.Checked) selected.Add(option.Key);
        string arguments = "-NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -File " +
            Quote(Bootstrap) + " -Dump " + Quote(dump.Text) +
            " -Optimization " + (optimizeRelease.Checked ? "2" : "0");
        if (saves.Text.Length != 0) arguments += " -Saves " + Quote(saves.Text);
        if (selected.Contains("uncensored")) arguments += " -PsxBin " + Quote(psxBin);
        if (sdkBox.Text.Length != 0) arguments += " -Sdk " + Quote(sdkBox.Text);
        if (decryptScript.Length != 0)
            arguments += " -PythonDecryptScript " + Quote(decryptScript) + " -PythonDecryptInterpreter " + Quote(decryptPython);
        if (selected.Count != 0) arguments += " -Patches " + Quote(string.Join(",", selected.ToArray()));
        if (installUsb.Checked) arguments += " -Install";
        deployingOnly = false;
        RunBootstrap(arguments, "Starting Android build");
    }

    private void StartDeployOnly(object sender, EventArgs e)
    {
        string arguments = "-NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -File " +
            Quote(Bootstrap) + " -DeployOnly";
        if (sdkBox.Text.Length != 0) arguments += " -Sdk " + Quote(sdkBox.Text);
        deployingOnly = true;
        RunBootstrap(arguments, "Installing APK and game files via USB");
    }

    private void RunBootstrap(string arguments, string initialStatus)
    {
        try
        {
            string powershell = Path.Combine(Environment.SystemDirectory, "WindowsPowerShell", "v1.0", "powershell.exe");
            worker = new Process { StartInfo = Command(powershell, arguments), EnableRaisingEvents = true };
            worker.OutputDataReceived += ReadBuildOutput;
            worker.ErrorDataReceived += ReadBuildOutput;
            worker.Exited += BuildExited;
            Directory.CreateDirectory(Work);
            buildLog = new StreamWriter(Path.Combine(Work, "AndroidSetup.log"), false, Encoding.UTF8) { AutoFlush = true };
            log.Clear();
            progress.Value = 0;
            status.Text = initialStatus;
            worker.Start();
            worker.BeginOutputReadLine();
            worker.BeginErrorReadLine();
            foreach (Button button in inputButtons) button.Enabled = false;
            RefreshState();
        }
        catch (Exception exc)
        {
            if (worker != null) worker.Dispose();
            if (buildLog != null) { buildLog.Dispose(); buildLog = null; }
            worker = null;
            status.Text = "Android build could not start.";
            log.AppendText(exc.Message);
            RefreshState();
        }
    }

    private void CancelBuild()
    {
        try
        {
            if (worker.HasExited) return;
            string taskkill = Path.Combine(Environment.SystemDirectory, "taskkill.exe");
            using (Process.Start(new ProcessStartInfo(taskkill, "/F /T /PID " + worker.Id) {
                UseShellExecute = false, CreateNoWindow = true
            })) { }
            status.Text = "Stopping Android build";
        }
        catch (Exception exc) { status.Text = exc.Message; }
    }

    private void ReadBuildOutput(object sender, DataReceivedEventArgs e)
    {
        if (e.Data == null || IsDisposed) return;
        BeginInvoke(new Action(delegate
        {
            if (buildLog != null) buildLog.WriteLine(e.Data);
            if (e.Data.StartsWith("##step|", StringComparison.Ordinal))
            {
                string[] fields = e.Data.Split(new[] { '|' }, 3);
                int value;
                if (fields.Length == 3 && int.TryParse(fields[1], out value) && value >= 0 && value <= 100)
                {
                    progress.Value = value;
                    status.Text = fields[2];
                }
            }
            else
            {
                if (progress.Value >= 66 && progress.Value < 90)
                {
                    Match ninja = Regex.Match(e.Data, @"^\[(\d+)/(\d+)\]");
                    int done, total;
                    if (ninja.Success && int.TryParse(ninja.Groups[1].Value, out done) &&
                        int.TryParse(ninja.Groups[2].Value, out total) && total > 0 && done <= total)
                    {
                        progress.Value = Math.Max(progress.Value, 66 + done * 23 / total);
                        status.Text = "Compiling Android ARM64 library (" + done + " of " + total + ")";
                    }
                }
                if (log.TextLength > 65000)
                {
                    log.Select(0, 12000);
                    log.SelectedText = "";
                }
                log.AppendText(e.Data + Environment.NewLine);
            }
        }));
    }

    private void BuildExited(object sender, EventArgs e)
    {
        var process = (Process)sender;
        process.WaitForExit();
        int code = process.ExitCode;
        BeginInvoke(new Action(delegate {
            process.Dispose();
            if (buildLog != null) { buildLog.Dispose(); buildLog = null; }
            worker = null;
            foreach (Button button in inputButtons) button.Enabled = true;
            RefreshState();
            if (code == 0)
                status.Text = deployingOnly ? "Installed APK and game files to device." : "Android APK ready. Use Install last build or Open APK folder.";
            else
                status.Text = "Android build stopped. The log shows where it failed.";
        }));
    }

    private static string LastApk()
    {
        try
        {
            string jsonPath = Path.Combine(Work, "LastAndroidBuild.json");
            if (!File.Exists(jsonPath)) return null;
            Match m = Regex.Match(File.ReadAllText(jsonPath), "\"apk\"\\s*:\\s*\"([^\"]+)\"");
            if (!m.Success) return null;
            string apk = m.Groups[1].Value.Replace("\\\\", "\\");
            string home = Path.GetFullPath(Work) + Path.DirectorySeparatorChar;
            return Path.GetFullPath(apk).StartsWith(home, StringComparison.OrdinalIgnoreCase) && File.Exists(apk) ? apk : null;
        }
        catch (IOException) { return null; }
        catch (ArgumentException) { return null; }
    }

    private void OpenLastBuildFolder()
    {
        string apk = LastApk();
        if (apk == null) return;
        string folderPath = Path.GetDirectoryName(apk);
        try { Process.Start(new ProcessStartInfo(folderPath) { WorkingDirectory = folderPath, UseShellExecute = true }); }
        catch (Exception exc) { status.Text = exc.Message; }
    }
}
