using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Net;
using System.Reflection;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;

[assembly: AssemblyTitle("Persona 2 PSP Recompiler")]
[assembly: AssemblyDescription("Open-source launcher that builds native Windows ports of Persona 2 (PSP) from user-supplied ISO dumps.")]
[assembly: AssemblyCompany("Persona2-PSP-Recomp Contributors")]
[assembly: AssemblyProduct("Persona 2 PSP Recompiler")]
[assembly: AssemblyCopyright("MIT License - Persona2-PSP-Recomp Contributors")]
[assembly: AssemblyVersion("1.2.3.0")]
[assembly: AssemblyFileVersion("1.2.3.0")]

internal sealed class SetupLauncher : Form
{
    private static readonly string Package = AppDomain.CurrentDomain.BaseDirectory;
    private static readonly string Source = Path.Combine(Package, "source");
    private static readonly string Inspector = Path.Combine(Package, "DiscInspector.exe");
    private static readonly string Bootstrap = Path.Combine(Source, "profiles/p2_common/tools/setup_bootstrap.ps1");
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

    private sealed class InstalledGame
    {
        public string Label;
        public string ExePath;
        public override string ToString() { return Label; }
    }

    private readonly TextBox dump = new TextBox();
    private readonly TextBox saves = new TextBox();
    private string decryptScript = "";
    private string decryptPython = "";
    private string psxBin = "";
    private string codeModsDir = "";
    private readonly ComboBox gameList = new ComboBox();
    private readonly TextBox log = new TextBox();
    private readonly Label status = new Label();
    private readonly Label patchHint = new Label();
    private readonly FlowLayoutPanel choices = new FlowLayoutPanel();
    private readonly ProgressBar progress = new ProgressBar();
    private static readonly Version CurrentVersion = new Version(1, 2, 2);
    private const long MinRecommendedFreeBytes = 10L * 1024L * 1024L * 1024L;
    private readonly Button build = new Button();
    private readonly Button play = new Button();
    private readonly Button video = new Button();
    private readonly Button savesMenuBtn = new Button();
    private readonly Button shortcutBtn = new Button();
    private readonly Button folder = new Button();
    private string updateUrl = "";
    private readonly Font patchTitleFont;
    private readonly Font patchDetailFont;
    private string stage, firstError;
    private bool cancelled;
    private readonly List<Button> inputButtons = new List<Button>();
    private readonly List<PatchOption> patches = new List<PatchOption>();
    private string profile = "";
    private string disc = "";
    private Process worker;
    private StreamWriter buildLog;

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
        using (var single = new Mutex(true, @"Local\Persona2RecompilerSetup", out acquired))
        {
            if (!acquired)
            {
                MessageBox.Show("The Persona 2 Recompiler is already open.", "Persona 2 Recompiler");
                return 1;
            }
            Application.Run(new SetupLauncher(args.Length == 1 && args[0] == "--smoke-ui"));
            return 0;
        }
    }

    private SetupLauncher(bool smoke)
    {
        Text = "Persona 2 PSP Recompiler  •  v1.2.3";
        if (File.Exists(Inspector)) Icon = Icon.ExtractAssociatedIcon(Inspector);
        BackColor = Background;
        ForeColor = Foreground;
        Font = new Font("Segoe UI", 10);
        patchTitleFont = new Font(Font, FontStyle.Bold);
        patchDetailFont = new Font(Font.FontFamily, 9f);
        StartPosition = FormStartPosition.CenterScreen;
        MinimumSize = new Size(840, 790);
        ClientSize = new Size(950, 800);
        AutoScaleMode = AutoScaleMode.Dpi;

        var root = new TableLayoutPanel { Dock = DockStyle.Fill, Padding = new Padding(25), ColumnCount = 2, RowCount = 2 };
        root.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 255));
        root.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        root.RowStyles.Add(new RowStyle(SizeType.Absolute, 82));
        root.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
        Controls.Add(root);

        var header = new Panel { Dock = DockStyle.Fill };
        header.Controls.Add(Title("Persona 2 PSP Recompiler", 27, Foreground, 0, 0, 600));
        header.Controls.Add(Title("1   Choose ISO      /      2   Select patches      /      3   Build and play", 11, Secondary, 0, 51, 570));
        var copyDiag = new Button();
        ConfigureButton(copyDiag, "Copy diagnostics", 136, false);
        copyDiag.Location = new Point(header.Width - 282, 9);
        copyDiag.Anchor = AnchorStyles.Top | AnchorStyles.Right;
        copyDiag.Click += delegate { CopyDiagnostics(); };
        var logs = new Button();
        ConfigureButton(logs, "Open setup log", 136, false);
        logs.Location = new Point(header.Width - 138, 9);
        logs.Anchor = AnchorStyles.Top | AnchorStyles.Right;
        logs.Click += delegate {
            string file = Path.Combine(Work, "Setup.log");
            if (!File.Exists(file)) { status.Text = "No build log yet. Choose an ISO and start a build."; return; }
            try { Process.Start(new ProcessStartInfo(file) { UseShellExecute = true }); }
            catch (Exception ex) { status.Text = ex.Message; }
        };
        header.Controls.Add(copyDiag);
        header.Controls.Add(logs);
        copyDiag.BringToFront();
        logs.BringToFront();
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
        form.Controls.Add(new Label {
            Text = "Choose a memory-stick copy to import PSP saves and any original Climax Theatre quests.",
            AutoSize = true, Dock = DockStyle.Top, ForeColor = Secondary, Margin = new Padding(0, 0, 0, 12)
        });
        var toolsRow = new FlowLayoutPanel { Dock = DockStyle.Top, Height = 38, Margin = new Padding(0, 0, 0, 2) };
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
        form.Controls.Add(new Label { Text = "Optional patches", AutoSize = true, Font = new Font(Font, FontStyle.Bold) });
        patchHint.AutoSize = true;
        patchHint.Dock = DockStyle.Top;
        patchHint.ForeColor = Secondary;
        patchHint.Font = patchDetailFont;
        patchHint.Margin = new Padding(0, 0, 0, 4);
        form.Controls.Add(patchHint);
        choices.Dock = DockStyle.Top;
        choices.Height = 196;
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
            "Replaces PSP button icons with Xbox glyphs (select PSP Original prompt style in F1 to display them).");
        AddPatch(choices, "english", "English translation", "NPJH50581",
            "Applies the fan English translation patch to a clean Japanese Eternal Punishment ISO.");
        AddPatch(choices, "ep-hd", "PPSSPP HD textures", "p2ep",
            "Installs the community UI Upscale v0.50 texture pack for Eternal Punishment.");
        AddPatch(choices, "ep-prompts", "Xbox button prompts", "p2ep",
            "Replaces PSP button icons with Xbox glyphs (select PSP Original prompt style in F1 to display them).");
        AddPatch(choices, "ep-opening", "Restored opening", "p2ep",
            "Installs the HD opening movie patch for Eternal Punishment.");
        AddPatch(choices, "autosave", "Auto-Save & Quick-Resume", "p2is|p2ep",
            "Enables periodic auto-saves, quick-save (F5) and quick-load (F9).");
        form.Controls.Add(choices);
        form.Controls.Add(new Label { Text = "Installed games", AutoSize = true, Font = new Font(Font, FontStyle.Bold), Margin = new Padding(0, 6, 0, 0) });
        gameList.Dock = DockStyle.Top;
        gameList.DropDownStyle = ComboBoxStyle.DropDownList;
        gameList.BackColor = PanelColor;
        gameList.ForeColor = Foreground;
        gameList.FlatStyle = FlatStyle.Flat;
        gameList.Margin = new Padding(0, 2, 0, 2);
        gameList.SelectedIndexChanged += delegate { UpdateGameButtons(); };
        form.Controls.Add(gameList);
        var actions = new FlowLayoutPanel { Dock = DockStyle.Top, Height = 46, Padding = new Padding(0, 5, 0, 1) };
        ConfigureButton(build, "Build game", 100, true);
        ConfigureButton(play, "Play", 72, false);
        ConfigureButton(video, "Video test", 90, false);
        ConfigureButton(savesMenuBtn, "Saves \u25BE", 84, false);
        ConfigureButton(shortcutBtn, "Tools \u25BE", 84, false);
        ConfigureButton(folder, "Open folder", 102, false);
        video.Click += delegate {
            var options = new ContextMenuStrip();
            options.Items.Add("Selected build \u2022 Neutral Vulkan", null, delegate { OpenBuild(true, "P2_VULKAN"); });
            options.Items.Add("Selected build \u2022 Software rendering", null, delegate { OpenBuild(true, "P2_SW_GPU"); });
            options.Show(video, 0, video.Height);
        };
        savesMenuBtn.Click += delegate { ShowSavesMenu(); };
        shortcutBtn.Click += delegate { ShowToolsMenu(); };
        actions.Controls.AddRange(new Control[] { build, play, video, savesMenuBtn, shortcutBtn, folder });
        build.Click += StartBuild;
        play.Click += delegate { OpenBuild(true); };
        folder.Click += delegate {
            if (worker == null) OpenBuild(false);
            else CancelBuild();
        };
        build.EnabledChanged += delegate {
            folder.Text = worker == null ? "Open folder" : "Cancel build";
        };
        RefreshGames(null);
        form.Controls.Add(actions);
        status.Dock = DockStyle.Top;
        status.Height = 30;
        status.Text = "Choose a PSP ISO to get started.";
        status.Click += delegate {
            if (!string.IsNullOrEmpty(updateUrl))
                try { Process.Start(new ProcessStartInfo(updateUrl) { UseShellExecute = true }); }
                catch (Exception) { }
        };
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
        log.Height = 62;
        log.Margin = new Padding(0, 6, 0, 0);
        log.Dock = DockStyle.Top;
        form.Controls.Add(log);
        RefreshPatches();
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
        else
        {
            Shown += delegate { CheckForUpdatesAsync(); };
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
        var line = new TableLayoutPanel { Dock = DockStyle.Top, ColumnCount = 2, Height = 46, Margin = new Padding(0) };
        line.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        line.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 135));
        field.Dock = DockStyle.Fill;
        field.ReadOnly = true;
        field.BackColor = PanelColor;
        field.ForeColor = Foreground;
        field.BorderStyle = BorderStyle.FixedSingle;
        field.Margin = new Padding(0, 6, 9, 0);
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
        switch (supported)
        {
            case "ULES01557": return "Requires the European version (ULES-01557).";
            case "ULUS10584": return "Requires the American version (ULUS-10584).";
            case "ULUS10584|ULES01557": return "Requires the American or European version (ULUS-10584 / ULES-01557).";
            case "NPJH50581": return "Requires Japanese Eternal Punishment (NPJH-50581).";
            case "p2ep": return "Requires Eternal Punishment (NPJH-50581 or ULJM-06081).";
            default: return "Works with Innocent Sin and Eternal Punishment.";
        }
    }

    private void AddPatch(FlowLayoutPanel panel, string key, string label, string supported, string description)
    {
        var card = new Panel { BackColor = CardDisabled, Margin = new Padding(2, 1, 2, 3), Width = 460, Height = 52 };
        var patch = new CheckBox {
            Name = key, Text = "", Tag = supported, Left = 8, Top = 5, Width = 18, Height = 18
        };
        // Separate label keeps disabled titles crisp on dark panels instead of WinForms' embossed gray text.
        var title = new Label {
            Text = label, Font = patchTitleFont, ForeColor = Foreground,
            Left = 28, Top = 4, Height = 20, AutoEllipsis = true, UseMnemonic = false
        };
        var detail = new Label {
            Text = description, Font = patchDetailFont, ForeColor = Secondary,
            Left = 28, Top = 23, AutoSize = true, UseMnemonic = false
        };
        title.Click += delegate {
            if (patch.Enabled) patch.Checked = !patch.Checked;
        };
        card.Controls.Add(patch);
        card.Controls.Add(title);
        card.Controls.Add(detail);
        var option = new PatchOption {
            Key = key, Description = description, Supported = supported,
            Card = card, Check = patch, Title = title, Detail = detail
        };
        if (key == "uncensored")
        {
            patch.CheckedChanged += delegate {
                psxBin = "";
                if (!patch.Checked) return;
                using (var dialog = new OpenFileDialog {
                    Title = "Choose the original Japanese Innocent Sin PS1 BIN (SLPS-02100)",
                    Filter = "PS1 raw disc image (*.bin)|*.bin" })
                {
                    if (dialog.ShowDialog(this) == DialogResult.OK) psxBin = dialog.FileName;
                    else patch.Checked = false;
                }
            };
        }
        if (key == "french" || key == "theatre")
        {
            patch.CheckedChanged += delegate {
                if (patch.Checked)
                {
                    string conflicting = key == "french" ? "theatre" : "french";
                    foreach (PatchOption other in patches)
                        if (other.Key == conflicting) other.Check.Checked = false;
                }
                if (key == "french") RefreshPatches();
            };
        }
        patches.Add(option);
        panel.Controls.Add(card);
    }

    private void LayoutPatchCards()
    {
        int innerWidth = Math.Max(340, choices.ClientSize.Width - SystemInformation.VerticalScrollBarWidth - 14);
        choices.SuspendLayout();
        foreach (PatchOption option in patches)
        {
            option.Card.Width = innerWidth;
            option.Title.Width = Math.Max(220, innerWidth - 36);
            option.Detail.MaximumSize = new Size(Math.Max(220, innerWidth - 36), 0);
            option.Detail.Top = option.Title.Bottom;
            option.Card.Height = option.Detail.Bottom + 5;
        }
        choices.ResumeLayout(true);
    }

    private bool IsPatchChecked(string key)
    {
        foreach (PatchOption option in patches)
            if (option.Key == key) return option.Check.Checked;
        return false;
    }

    private void RefreshPatches()
    {
        bool hasIso = profile != "";
        patchHint.Text = hasIso
            ? "Enabled patches match " + disc + " (" + (profile == "p2is" ? "Innocent Sin" : "Eternal Punishment") + "). Unavailable patches show why."
            : "Choose a PSP ISO above to unlock compatible patches. All options are listed below.";

        bool frenchSelected = IsPatchChecked("french");
        var compatible = new List<PatchOption>();
        var incompatible = new List<PatchOption>();
        foreach (PatchOption option in patches)
        {
            string[] tags = option.Supported.Split('|');
            option.Compatible = hasIso && (Array.IndexOf(tags, disc) >= 0 || Array.IndexOf(tags, profile) >= 0);
            if (!option.Compatible) option.Check.Checked = false;
            option.Check.Enabled = option.Compatible && worker == null;
            option.Title.ForeColor = option.Compatible ? Foreground : Muted;
            option.Title.Cursor = option.Check.Enabled ? Cursors.Hand : Cursors.Default;
            option.Card.BackColor = option.Compatible ? CardEnabled : CardDisabled;
            option.Detail.ForeColor = option.Compatible ? Secondary : Muted;
            if (!hasIso)
                option.Detail.Text = option.Description + Environment.NewLine + RequirementText(option.Supported);
            else if (!option.Compatible)
                option.Detail.Text = option.Description + Environment.NewLine + "Unavailable: " + RequirementText(option.Supported);
            else if (option.Key == "is-hd" && disc == "ULES01557" && frenchSelected)
                option.Detail.Text = "Installs Karasu's GameBanana HD UI texture pack and overlays the French HD add-on.";
            else
                option.Detail.Text = option.Description;
            if (option.Compatible) compatible.Add(option);
            else incompatible.Add(option);
        }
        choices.SuspendLayout();
        int index = 0;
        foreach (PatchOption option in compatible) choices.Controls.SetChildIndex(option.Card, index++);
        foreach (PatchOption option in incompatible) choices.Controls.SetChildIndex(option.Card, index++);
        choices.ResumeLayout(false);
        LayoutPatchCards();
        build.Enabled = hasIso && worker == null;
        UpdateGameButtons();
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
        RefreshPatches();
    }

    private void ChooseSaves(object sender, EventArgs e)
    {
        using (var dialog = new FolderBrowserDialog { Description = "Choose a PSP memory-stick copy, SAVEDATA folder or save slot.", ShowNewFolderButton = false })
        {
            if (dialog.ShowDialog(this) == DialogResult.OK) saves.Text = dialog.SelectedPath;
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
        try
        {
            string root = Path.GetPathRoot(Work);
            if (!string.IsNullOrEmpty(root))
            {
                var drive = new DriveInfo(root);
                if (drive.AvailableFreeSpace < MinRecommendedFreeBytes)
                {
                    double gb = drive.AvailableFreeSpace / 1073741824.0;
                    var answer = MessageBox.Show(
                        this,
                        string.Format("Only {0:N1} GB free on {1}. Building a Persona 2 game typically needs ~10 GB.\n\nContinue anyway?", gb, root),
                        "Low disk space",
                        MessageBoxButtons.YesNo,
                        MessageBoxIcon.Warning);
                    if (answer != DialogResult.Yes) return;
                }
            }
        }
        catch (Exception) { }
        var selected = new List<string>();
        foreach (PatchOption option in patches)
            if (option.Compatible && option.Check.Checked) selected.Add(option.Key);
        string arguments = "-NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -File " +
            Quote(Bootstrap) + " -Dump " + Quote(dump.Text);
        if (saves.Text.Length != 0) arguments += " -Saves " + Quote(saves.Text);
        if (selected.Contains("uncensored")) arguments += " -PsxBin " + Quote(psxBin);
        if (codeModsDir.Length != 0) arguments += " -CodeMods " + Quote(codeModsDir);
        if (decryptScript.Length != 0)
            arguments += " -PythonDecryptScript " + Quote(decryptScript) + " -PythonDecryptInterpreter " + Quote(decryptPython);
        if (selected.Count != 0) arguments += " -Patches " + Quote(string.Join(",", selected.ToArray()));
        try
        {
            string powershell = Path.Combine(Environment.SystemDirectory, "WindowsPowerShell", "v1.0", "powershell.exe");
            worker = new Process { StartInfo = Command(powershell, arguments), EnableRaisingEvents = true };
            worker.OutputDataReceived += ReadBuildOutput;
            worker.ErrorDataReceived += ReadBuildOutput;
            worker.Exited += BuildExited;
            Directory.CreateDirectory(Work);
            string logFile = Path.Combine(Work, "Setup.log");
            if (File.Exists(logFile)) File.Copy(logFile, Path.Combine(Work, "Setup.previous.log"), true);
            buildLog = new StreamWriter(logFile, false, Encoding.UTF8) { AutoFlush = true };
            cancelled = false;
            stage = "Starting setup";
            firstError = null;
            buildLog.WriteLine("Persona 2 Recompiler v1.2.3 | " + disc + " | " + DateTime.Now.ToString("s"));
            log.Clear();
            progress.Value = 0;
            status.Text = "Starting setup";
            worker.Start();
            worker.BeginOutputReadLine();
            worker.BeginErrorReadLine();
            foreach (Button button in inputButtons) button.Enabled = false;
            gameList.Enabled = false;
            RefreshPatches();
        }
        catch (Exception exc)
        {
            if (worker != null) worker.Dispose();
            if (buildLog != null) { buildLog.Dispose(); buildLog = null; }
            worker = null;
            status.Text = "Setup could not start.";
            log.AppendText(exc.Message);
            RefreshPatches();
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
            status.Text = "Stopping setup";
            cancelled = true;
        }
        catch (Exception exc) { status.Text = exc.Message; }
    }

    private void ReadBuildOutput(object sender, DataReceivedEventArgs e)
    {
        if (e.Data == null || IsDisposed) return;
        BeginInvoke(new Action(delegate
        {
            if (e.Data.StartsWith("##dl|", StringComparison.Ordinal))
            {
                string[] dl = e.Data.Split(new[] { '|' }, 4);
                if (dl.Length >= 3)
                    status.Text = dl[1] + "  \u2014  " + dl[2];
                return;
            }
            if (buildLog != null) buildLog.WriteLine(e.Data);
            if (firstError == null && Regex.IsMatch(e.Data, @"^(CMake Error|Setup failed:|Unable to unpack|Could not download)|: (fatal )?error:|preprocessing failed", RegexOptions.IgnoreCase))
                firstError = e.Data;
            if (e.Data.StartsWith("##step|", StringComparison.Ordinal))
            {
                string[] fields = e.Data.Split(new[] { '|' }, 3);
                int value;
                if (fields.Length == 3 && int.TryParse(fields[1], out value) && value >= 0 && value <= 100)
                {
                    progress.Value = value;
                    stage = status.Text = fields[2];
                    firstError = null;
                    log.AppendText(Environment.NewLine + stage + Environment.NewLine);
                }
            }
            else
            {
                if (progress.Value >= 66 && progress.Value < 94)
                {
                    Match ninja = Regex.Match(e.Data, @"^\[(\d+)/(\d+)\]");
                    int done, total;
                    if (ninja.Success && int.TryParse(ninja.Groups[1].Value, out done) &&
                        int.TryParse(ninja.Groups[2].Value, out total) && total > 0 && done <= total)
                    {
                        progress.Value = Math.Max(progress.Value, 66 + done * 27 / total);
                        status.Text = "Building the Windows game (" + done + " of " + total + ")";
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
            if (buildLog != null) buildLog.WriteLine("Setup exit code: " + code);
            if (buildLog != null) { buildLog.Dispose(); buildLog = null; }
            worker = null;
            foreach (Button button in inputButtons) button.Enabled = true;
            RefreshGames(code == 0 ? LastGame() : null);
            RefreshPatches();
            build.Text = code == 0 ? "Build game" : "Retry build";
            status.Text = code == 0 ? "Build complete. Select Play to launch your game." :
                cancelled ? "Cancelled. Verified downloads are kept." : "Build failed (exit " + code + "). Open setup log or Copy diagnostics.";
            if (code != 0 && !cancelled)
                log.AppendText(Environment.NewLine + stage + Environment.NewLine +
                    (firstError ?? "Review the preceding output.") + Environment.NewLine +
                    (progress.Value <= 13 ? "Check free space and internet access. Retry reuses verified packages." :
                    "Retry with the same ISO and patches. Keep the Games folder to preserve saves.") + Environment.NewLine);
        }));
    }

    private static string LastGame()
    {
        try
        {
            string path = File.ReadAllText(Path.Combine(Work, "LastGame.txt")).Trim();
            string home = Path.GetFullPath(Path.Combine(Work, "Games")) + Path.DirectorySeparatorChar;
            return Path.GetFullPath(path).StartsWith(home, StringComparison.OrdinalIgnoreCase) && File.Exists(path) ? path : null;
        }
        catch (IOException) { return null; }
        catch (ArgumentException) { return null; }
    }

    private static void CopyDirectory(string sourceDir, string targetDir)
    {
        Directory.CreateDirectory(targetDir);
        foreach (string file in Directory.GetFiles(sourceDir))
            File.Copy(file, Path.Combine(targetDir, Path.GetFileName(file)), true);
        foreach (string dir in Directory.GetDirectories(sourceDir))
            CopyDirectory(dir, Path.Combine(targetDir, Path.GetFileName(dir)));
    }

    private static string DescribeMods(string gameDir)
    {
        string modsDir = Path.Combine(gameDir, "mods");
        if (!Directory.Exists(modsDir)) return "";
        var tags = new List<string>();
        if (Directory.Exists(Path.Combine(modsDir, "is-hd-fr"))) tags.Add("FR-HD");
        else if (Directory.Exists(Path.Combine(modsDir, "308752")) || Directory.Exists(Path.Combine(modsDir, "ep-ppsspp"))) tags.Add("HD");
        if (Directory.Exists(Path.Combine(modsDir, "451629"))) tags.Add("Portraits");
        if (Directory.Exists(Path.Combine(modsDir, "458681"))) tags.Add("Theatre");
        if (Directory.Exists(Path.Combine(modsDir, "autosave"))) tags.Add("Auto-Save");
        return tags.Count == 0 ? "" : " (" + string.Join(", ", tags.ToArray()) + ")";
    }

    private static List<InstalledGame> ListInstalledGames()
    {
        var found = new List<InstalledGame>();
        string gamesRoot = Path.Combine(Work, "Games");
        if (!Directory.Exists(gamesRoot)) return found;
        var dirs = new List<string>(Directory.GetDirectories(gamesRoot));
        dirs.Sort(StringComparer.OrdinalIgnoreCase);
        foreach (string dir in dirs)
        {
            string name = Path.GetFileName(dir);
            Match m = Regex.Match(name, @"^(p2is|p2ep)-([0-9a-f]{16})$", RegexOptions.IgnoreCase);
            if (!m.Success) continue;
            string prof = m.Groups[1].Value.ToLowerInvariant();
            string exe = Path.Combine(dir, "build", "bin", prof + ".exe");
            if (!File.Exists(exe)) continue;
            string title = prof == "p2is" ? "Innocent Sin" : "Eternal Punishment";
            string shortId = m.Groups[2].Value.Substring(8, 8).ToLowerInvariant();
            string mods = DescribeMods(Path.Combine(dir, "build", "bin", "game"));
            found.Add(new InstalledGame {
                Label = title + mods + "   \u2022   " + shortId,
                ExePath = Path.GetFullPath(exe)
            });
        }
        return found;
    }

    private void RefreshGames(string selectExe)
    {
        string target = selectExe;
        if (target == null)
        {
            var current = gameList.SelectedItem as InstalledGame;
            target = current != null ? current.ExePath : LastGame();
        }
        var games = ListInstalledGames();
        gameList.BeginUpdate();
        gameList.Items.Clear();
        int chosen = -1;
        for (int i = 0; i < games.Count; i++)
        {
            gameList.Items.Add(games[i]);
            if (target != null && string.Equals(games[i].ExePath, Path.GetFullPath(target), StringComparison.OrdinalIgnoreCase))
                chosen = i;
        }
        if (games.Count > 0) gameList.SelectedIndex = chosen >= 0 ? chosen : 0;
        gameList.EndUpdate();
        UpdateGameButtons();
    }

    private void UpdateGameButtons()
    {
        bool idle = worker == null;
        bool hasGame = SelectedGame() != null;
        gameList.Enabled = idle && gameList.Items.Count > 0;
        play.Enabled = video.Enabled = savesMenuBtn.Enabled = idle && hasGame;
        shortcutBtn.Enabled = idle;
        folder.Enabled = !idle || hasGame;
    }

    private void ShowToolsMenu()
    {
        bool hasGame = SelectedGame() != null;
        var menu = new ContextMenuStrip();
        var shortcutItem = menu.Items.Add("Create Desktop shortcut", null, delegate { CreateDesktopShortcut(); });
        shortcutItem.Enabled = hasGame;
        menu.Items.Add(new ToolStripSeparator());
        var installZip = menu.Items.Add("Install HD texture pack (ZIP)...", null, delegate { InstallManualHdPack(false); });
        installZip.Enabled = hasGame;
        var installDir = menu.Items.Add("Install HD texture pack (folder)...", null, delegate { InstallManualHdPack(true); });
        installDir.Enabled = hasGame;
        menu.Items.Add(new ToolStripSeparator());
        string modLabel = codeModsDir.Length == 0
            ? "Select code mods folder (build-time C++)..."
            : "Code mods: " + Path.GetFileName(codeModsDir) + " (change...)";
        menu.Items.Add(modLabel, null, delegate { ChooseCodeMods(); });
        if (codeModsDir.Length != 0)
            menu.Items.Add("Clear code mods", null, delegate { codeModsDir = ""; status.Text = "Code mods cleared."; });
        menu.Show(shortcutBtn, 0, shortcutBtn.Height);
    }

    private void ChooseCodeMods()
    {
        var ok = MessageBox.Show(this,
            "Build-time code mods compile arbitrary C/C++ directly into your game executable.\n" +
            "Only enable p2mod.json mods from authors whose code you trust.\n\nSelect a code mods folder?",
            "Trusted code mods", MessageBoxButtons.YesNo, MessageBoxIcon.Warning);
        if (ok != DialogResult.Yes) return;
        using (var dialog = new FolderBrowserDialog { Description = "Choose a CodeMods folder (or a single mod folder containing p2mod.json).", ShowNewFolderButton = false })
        {
            if (dialog.ShowDialog(this) != DialogResult.OK) return;
            codeModsDir = dialog.SelectedPath;
            status.Text = "Code mods selected: " + Path.GetFileName(codeModsDir) + " (applied on next Build game).";
        }
    }

    private void InstallManualHdPack(bool isFolder)
    {
        string exe = SelectedGame();
        if (exe == null) { status.Text = "Build a game first before installing a texture pack."; return; }
        string chosen = "";
        if (isFolder)
        {
            using (var dialog = new FolderBrowserDialog { Description = "Choose an extracted PPSSPP HD texture pack folder (containing textures.ini or PNG files).", ShowNewFolderButton = false })
            {
                if (dialog.ShowDialog(this) != DialogResult.OK) return;
                chosen = dialog.SelectedPath;
            }
        }
        else
        {
            using (var dialog = new OpenFileDialog { Title = "Choose a PPSSPP HD texture pack ZIP", Filter = "ZIP archive (*.zip)|*.zip" })
            {
                if (dialog.ShowDialog(this) != DialogResult.OK) return;
                chosen = dialog.FileName;
            }
        }
        string python = FindPythonForTools();
        if (python == null)
        {
            status.Text = "Run Build game once first (or install Python) to import texture pack ZIPs.";
            return;
        }
        string script = Path.Combine(Source, "profiles", "p2_common", "tools", "p2_mods.py");
        string gameDir = Path.Combine(Path.GetDirectoryName(exe), "game");
        try
        {
            status.Text = "Installing HD texture pack...";
            using (Process p = Process.Start(Command(python, Quote(script) + " --game-dir " + Quote(gameDir) + " install-pack --archive " + Quote(chosen))))
            {
                string stdout = p.StandardOutput.ReadToEnd().Trim();
                string stderr = p.StandardError.ReadToEnd().Trim();
                p.WaitForExit();
                status.Text = p.ExitCode == 0
                    ? (stdout.Length > 0 ? stdout : "HD texture pack installed. Enable HD Textures in F1.")
                    : ("Pack install failed: " + (stderr.Length > 0 ? stderr : stdout));
            }
        }
        catch (Exception exc) { status.Text = "Pack install failed: " + exc.Message; }
    }

    private static string FindPythonForTools()
    {
        string tcRoot = Path.Combine(Work, "Toolchain");
        if (Directory.Exists(tcRoot))
        {
            foreach (string dir in Directory.GetDirectories(tcRoot))
            {
                string candidate = Path.Combine(dir, "ucrt64", "bin", "python.exe");
                if (File.Exists(candidate)) return candidate;
            }
        }
        if (File.Exists(@"C:\msys64\ucrt64\bin\python.exe")) return @"C:\msys64\ucrt64\bin\python.exe";
        foreach (string name in new[] { "python.exe", "python3.exe" })
        {
            string pathEnv = Environment.GetEnvironmentVariable("PATH") ?? "";
            foreach (string entry in pathEnv.Split(Path.PathSeparator))
            {
                try
                {
                    string p = Path.Combine(entry.Trim(), name);
                    if (File.Exists(p)) return p;
                }
                catch (ArgumentException) { }
            }
        }
        return null;
    }

    private string SelectedGame()
    {
        var item = gameList.SelectedItem as InstalledGame;
        if (item != null && File.Exists(item.ExePath)) return item.ExePath;
        return LastGame();
    }

    private static string RedactPaths(string text)
    {
        if (string.IsNullOrEmpty(text)) return "";
        string output = text;
        string localAppData = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
        string profileDir = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
        if (!string.IsNullOrEmpty(localAppData))
            output = Regex.Replace(output, Regex.Escape(localAppData), "%LOCALAPPDATA%", RegexOptions.IgnoreCase);
        if (!string.IsNullOrEmpty(profileDir))
            output = Regex.Replace(output, Regex.Escape(profileDir), "%USERPROFILE%", RegexOptions.IgnoreCase);
        return output;
    }

    private void CopyDiagnostics()
    {
        try
        {
            var sb = new StringBuilder();
            sb.AppendLine("Persona 2 PSP Recompiler v1.2.3 Diagnostics");
            sb.AppendLine("OS: " + Environment.OSVersion + (Environment.Is64BitOperatingSystem ? " (x64)" : " (x86)"));
            sb.AppendLine(".NET: " + Environment.Version);
            try
            {
                string root = Path.GetPathRoot(Work);
                var drive = new DriveInfo(root);
                sb.AppendLine(string.Format("Free space on {0}: {1:N1} GB / {2:N1} GB",
                    root, drive.AvailableFreeSpace / 1073741824.0, drive.TotalSize / 1073741824.0));
            }
            catch (Exception) { }
            var selectedPatches = new List<string>();
            foreach (PatchOption option in patches)
                if (option.Compatible && option.Check.Checked) selectedPatches.Add(option.Key);
            sb.AppendLine("ISO disc/profile: " + (disc == "" ? "(none)" : disc + " / " + profile));
            sb.AppendLine("Selected patches: " + (selectedPatches.Count == 0 ? "(none)" : string.Join(", ", selectedPatches.ToArray())));
            sb.AppendLine("Installed builds: " + ListInstalledGames().Count);
            if (!string.IsNullOrEmpty(stage)) sb.AppendLine("Last stage: " + stage);
            if (!string.IsNullOrEmpty(firstError)) sb.AppendLine("First error: " + RedactPaths(firstError));
            string logFile = Path.Combine(Work, "Setup.log");
            string tailSource = "";
            if (File.Exists(logFile))
            {
                try
                {
                    using (var fs = new FileStream(logFile, FileMode.Open, FileAccess.Read, FileShare.ReadWrite))
                    using (var sr = new StreamReader(fs, Encoding.UTF8))
                        tailSource = sr.ReadToEnd();
                }
                catch (IOException) { tailSource = log.Text; }
            }
            else tailSource = log.Text;
            if (!string.IsNullOrWhiteSpace(tailSource))
            {
                string[] lines = tailSource.Replace("\r\n", "\n").Split('\n');
                int start = Math.Max(0, lines.Length - 60);
                sb.AppendLine("--- Setup log tail ---");
                for (int i = start; i < lines.Length; i++)
                    sb.AppendLine(RedactPaths(lines[i]));
            }
            Clipboard.SetText(sb.ToString());
            status.Text = "Diagnostics copied to clipboard (personal paths redacted).";
        }
        catch (Exception exc) { status.Text = "Could not copy diagnostics: " + exc.Message; }
    }

    private void ShowSavesMenu()
    {
        string targetExe = SelectedGame();
        if (targetExe == null) { status.Text = "Build a game first to manage saves."; return; }
        var menu = new ContextMenuStrip();
        menu.Items.Add("Backup saves to folder...", null, delegate { BackupSaves(); });
        menu.Items.Add("Restore saves from folder...", null, delegate { RestoreSavesFromFolder(); });
        var migrateItem = new ToolStripMenuItem("Migrate saves from another build");
        var allGames = ListInstalledGames();
        int added = 0;
        foreach (InstalledGame g in allGames)
        {
            if (string.Equals(g.ExePath, Path.GetFullPath(targetExe), StringComparison.OrdinalIgnoreCase)) continue;
            InstalledGame src = g;
            migrateItem.DropDownItems.Add(src.Label, null, delegate { MigrateSavesFrom(src.ExePath, targetExe); });
            added++;
        }
        if (added == 0) migrateItem.Enabled = false;
        menu.Items.Add(migrateItem);
        menu.Show(savesMenuBtn, 0, savesMenuBtn.Height);
    }

    private static int CopySaveTree(string sourceDir, string targetDir, bool overwrite)
    {
        int copied = 0;
        Directory.CreateDirectory(targetDir);
        foreach (string file in Directory.GetFiles(sourceDir))
        {
            string dest = Path.Combine(targetDir, Path.GetFileName(file));
            if (overwrite || !File.Exists(dest))
            {
                File.Copy(file, dest, overwrite);
                copied++;
            }
        }
        foreach (string dir in Directory.GetDirectories(sourceDir))
            copied += CopySaveTree(dir, Path.Combine(targetDir, Path.GetFileName(dir)), overwrite);
        return copied;
    }

    private void MigrateSavesFrom(string srcExe, string dstExe)
    {
        string srcPsp = Path.Combine(Path.GetDirectoryName(srcExe), "game", "ms0", "PSP");
        string dstPsp = Path.Combine(Path.GetDirectoryName(dstExe), "game", "ms0", "PSP");
        if (!Directory.Exists(Path.Combine(srcPsp, "SAVEDATA")) && !Directory.Exists(Path.Combine(srcPsp, "AUTOSAVE")))
        {
            status.Text = "No SAVEDATA or AUTOSAVE found in the source build.";
            return;
        }
        var res = MessageBox.Show(this,
            "Overwrite matching save files if they already exist in the selected build?\n\nYes = Overwrite existing\nNo = Copy only missing slots\nCancel = Abort",
            "Migrate saves", MessageBoxButtons.YesNoCancel, MessageBoxIcon.Question);
        if (res == DialogResult.Cancel) return;
        bool overwrite = res == DialogResult.Yes;
        int total = 0;
        try
        {
            foreach (string sub in new[] { "SAVEDATA", "AUTOSAVE" })
            {
                string s = Path.Combine(srcPsp, sub);
                if (Directory.Exists(s)) total += CopySaveTree(s, Path.Combine(dstPsp, sub), overwrite);
            }
            status.Text = "Migrated " + total + " save file(s).";
        }
        catch (Exception exc) { status.Text = "Migration failed: " + exc.Message; }
    }

    private void RestoreSavesFromFolder()
    {
        string exe = SelectedGame();
        if (exe == null) { status.Text = "Build a game first before restoring saves."; return; }
        using (var dialog = new FolderBrowserDialog { Description = "Choose a Persona2-Saves backup folder containing SAVEDATA or AUTOSAVE.", ShowNewFolderButton = false })
        {
            if (dialog.ShowDialog(this) != DialogResult.OK) return;
            string srcBase = dialog.SelectedPath;
            string dstPsp = Path.Combine(Path.GetDirectoryName(exe), "game", "ms0", "PSP");
            string srcSave = Path.Combine(srcBase, "SAVEDATA");
            string srcAuto = Path.Combine(srcBase, "AUTOSAVE");
            if (!Directory.Exists(srcSave) && !Directory.Exists(srcAuto))
            {
                status.Text = "Selected folder does not contain SAVEDATA or AUTOSAVE.";
                return;
            }
            var res = MessageBox.Show(this,
                "Overwrite existing save files if conflicts are found?\n\nYes = Overwrite existing\nNo = Keep existing (restore missing only)\nCancel = Abort",
                "Restore saves", MessageBoxButtons.YesNoCancel, MessageBoxIcon.Question);
            if (res == DialogResult.Cancel) return;
            bool overwrite = res == DialogResult.Yes;
            int count = 0;
            try
            {
                if (Directory.Exists(srcSave)) count += CopySaveTree(srcSave, Path.Combine(dstPsp, "SAVEDATA"), overwrite);
                if (Directory.Exists(srcAuto)) count += CopySaveTree(srcAuto, Path.Combine(dstPsp, "AUTOSAVE"), overwrite);
                status.Text = "Restored " + count + " save file(s).";
            }
            catch (Exception exc) { status.Text = "Restore failed: " + exc.Message; }
        }
    }

    private void CreateDesktopShortcut()
    {
        string exe = SelectedGame();
        if (exe == null) { status.Text = "Build a game first to create a shortcut."; return; }
        var item = gameList.SelectedItem as InstalledGame;
        string rawName = item != null ? item.Label : Path.GetFileNameWithoutExtension(exe);
        string safeName = Regex.Replace(rawName.Replace("\u2022", "-"), @"[\\/:*?""<>|]", "").Trim();
        if (string.IsNullOrEmpty(safeName)) safeName = "Persona 2";
        string lnkPath = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory), "Persona 2 - " + safeName + ".lnk");
        try
        {
            Type shellType = Type.GetTypeFromProgID("WScript.Shell");
            if (shellType == null) { status.Text = "Windows Script Host unavailable."; return; }
            object shell = Activator.CreateInstance(shellType);
            object shortcut = shellType.InvokeMember("CreateShortcut", BindingFlags.InvokeMethod, null, shell, new object[] { lnkPath });
            Type scType = shortcut.GetType();
            scType.InvokeMember("TargetPath", BindingFlags.SetProperty, null, shortcut, new object[] { exe });
            scType.InvokeMember("WorkingDirectory", BindingFlags.SetProperty, null, shortcut, new object[] { Path.GetDirectoryName(exe) });
            scType.InvokeMember("Description", BindingFlags.SetProperty, null, shortcut, new object[] { "Launch Persona 2 (" + safeName + ")" });
            scType.InvokeMember("Save", BindingFlags.InvokeMethod, null, shortcut, null);
            status.Text = "Desktop shortcut created: " + Path.GetFileName(lnkPath);
        }
        catch (Exception exc) { status.Text = "Shortcut failed: " + exc.Message; }
    }

    private void CheckForUpdatesAsync()
    {
        ThreadPool.QueueUserWorkItem(delegate
        {
            try
            {
                ServicePointManager.SecurityProtocol |= SecurityProtocolType.Tls12;
                var req = (HttpWebRequest)WebRequest.Create("https://api.github.com/repos/Saumayd/Persona2-PSP-Recomp/releases/latest");
                req.UserAgent = "Persona2Recompiler/" + CurrentVersion;
                req.Accept = "application/vnd.github+json";
                req.Timeout = 6000;
                req.ReadWriteTimeout = 6000;
                using (var resp = (HttpWebResponse)req.GetResponse())
                using (var sr = new StreamReader(resp.GetResponseStream(), Encoding.UTF8))
                {
                    string json = sr.ReadToEnd();
                    Match m = Regex.Match(json, @"""tag_name""\s*:\s*""v?(\d+\.\d+(?:\.\d+)?)""");
                    if (!m.Success) return;
                    Version latest = new Version(m.Groups[1].Value);
                    if (latest.CompareTo(CurrentVersion) <= 0 || IsDisposed) return;
                    BeginInvoke(new Action(delegate
                    {
                        updateUrl = "https://github.com/Saumayd/Persona2-PSP-Recomp/releases/latest";
                        status.Cursor = Cursors.Hand;
                        status.ForeColor = Accent;
                        status.Text = "Update available: v" + latest + " (click here to open GitHub Releases)";
                    }));
                }
            }
            catch (Exception) { }
        });
    }

    private void BackupSaves()
    {
        string exe = SelectedGame();
        if (exe == null) { status.Text = "Build a game first before backing up saves."; return; }
        string pspDir = Path.Combine(Path.GetDirectoryName(exe), "game", "ms0", "PSP");
        string saveData = Path.Combine(pspDir, "SAVEDATA");
        string autoSave = Path.Combine(pspDir, "AUTOSAVE");
        if (!Directory.Exists(saveData) && !Directory.Exists(autoSave))
        {
            status.Text = "No SAVEDATA or AUTOSAVE folder found in the selected build yet.";
            return;
        }
        using (var dialog = new FolderBrowserDialog { Description = "Choose where to save a backup copy of your Persona 2 saves." })
        {
            if (dialog.ShowDialog(this) != DialogResult.OK) return;
            string stamp = DateTime.Now.ToString("yyyyMMdd-HHmmss");
            string dest = Path.Combine(dialog.SelectedPath, "Persona2-Saves-" + stamp);
            try
            {
                if (Directory.Exists(saveData)) CopyDirectory(saveData, Path.Combine(dest, "SAVEDATA"));
                if (Directory.Exists(autoSave)) CopyDirectory(autoSave, Path.Combine(dest, "AUTOSAVE"));
                status.Text = "Saves backed up to " + dest;
            }
            catch (Exception exc) { status.Text = "Backup failed: " + exc.Message; }
        }
    }

    private void OpenBuild(bool launch, string test = null)
    {
        string exe = SelectedGame();
        if (exe == null) return;
        string folder = Path.GetDirectoryName(exe);
        try {
            var start = new ProcessStartInfo(launch ? exe : folder) { WorkingDirectory = folder, UseShellExecute = test == null };
            if (test != null) {
                start.EnvironmentVariables.Remove("P2_SW_GPU");
                start.EnvironmentVariables.Remove("P2_VULKAN");
                foreach (string key in new[] { test, "P2_SAFE_VIDEO", "P2_NO_CONFIG_SAVE" }) start.EnvironmentVariables[key] = "1";
                start.EnvironmentVariables["P2_SHADER"] = "0";
                start.EnvironmentVariables["P2_XBRZ"] = "0";
                start.EnvironmentVariables["P2_AA"] = "0";
                start.EnvironmentVariables["P2_INTERNAL_SCALE"] = "1";
                status.Text = "Video test only. Close the game and use Play for your usual settings.";
            }
            Process.Start(start);
        }
        catch (Exception exc) { status.Text = exc.Message; }
    }
}
