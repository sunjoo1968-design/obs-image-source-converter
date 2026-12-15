using System.Diagnostics;
using System.Text.Json;

namespace ObsImageSourceConverter;

internal sealed class ConverterForm : Form
{
    private static readonly string DefaultDirectory = Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "obs-studio", "basic", "scenes");
    private const string PluginPage = "https://github.com/YorVeX/xObsAsyncImageSource/releases";

    private readonly ComboBox collections = new() { DropDownStyle = ComboBoxStyle.DropDownList, Dock = DockStyle.Fill };
    private readonly Label pathLabel = new()
    {
        Dock = DockStyle.Fill, ForeColor = Color.DimGray, AutoEllipsis = true
    };
    private readonly Label obsStatus = new() { AutoSize = true };
    private readonly Label counts = new() { AutoSize = true, Dock = DockStyle.Fill };
    private readonly StatusStrip footer = new() { SizingGrip = false };
    private readonly ToolStripStatusLabel activity = new() { Spring = true, TextAlign = ContentAlignment.MiddleLeft };
    private readonly DataGridView grid = new()
    {
        Dock = DockStyle.Fill,
        ReadOnly = true,
        BackgroundColor = SystemColors.Window,
        AllowUserToAddRows = false,
        AllowUserToDeleteRows = false,
        AllowUserToResizeRows = false,
        MultiSelect = true,
        RowHeadersVisible = false,
        SelectionMode = DataGridViewSelectionMode.FullRowSelect,
        AutoSizeColumnsMode = DataGridViewAutoSizeColumnsMode.Fill,
        AutoSizeRowsMode = DataGridViewAutoSizeRowsMode.AllCellsExceptHeaders,
        AccessibleName = "이미지 소스 목록"
    };
    private readonly Button selectedAsync;
    private readonly Button allAsync;
    private readonly Button selectedStandard;
    private readonly Button allStandard;
    private readonly Button restore;
    private readonly System.Windows.Forms.Timer obsTimer = new() { Interval = 1000 };
    private SceneCollection? collection;
    private bool obsRunning;

    private sealed record Choice(string Path)
    {
        public override string ToString() => System.IO.Path.GetFileNameWithoutExtension(Path);
    }

    public ConverterForm(string? startupPath)
    {
        Text = $"OBS 이미지 소스 변환기 · SunjooAn v{Program.Release}";
        Font = new Font("맑은 고딕", 10);
        AutoScaleMode = AutoScaleMode.Dpi;
        MinimumSize = new Size(790, 465);
        ClientSize = new Size(970, 565);
        StartPosition = FormStartPosition.CenterScreen;

        var layout = new TableLayoutPanel
        {
            Dock = DockStyle.Fill, ColumnCount = 1, Padding = new Padding(18, 12, 18, 8)
        };
        layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        Controls.Add(layout);
        Controls.Add(footer);
        footer.Items.Add(activity);
        footer.Items.Add(new ToolStripStatusLabel($"제작자 SunjooAn · v{Program.Release}"));

        var header = new Label
        {
            Text = "OBS 이미지 소스 변환기",
            Font = new Font(Font.FontFamily, 18, FontStyle.Bold),
            ForeColor = Color.FromArgb(28, 46, 75),
            AutoSize = true,
            Margin = new Padding(3, 0, 3, 8)
        };
        AddRow(layout, header);

        var picker = new TableLayoutPanel { ColumnCount = 4, AutoSize = true, Dock = DockStyle.Fill };
        picker.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        picker.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        picker.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        picker.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        picker.Controls.Add(new Label { Text = "장면 모음", AutoSize = true, Anchor = AnchorStyles.Left }, 0, 0);
        collections.AccessibleName = "OBS 장면 모음";
        picker.Controls.Add(collections, 1, 0);
        picker.Controls.Add(MakeButton("JSON 열기…", (_, _) => ChooseCollection()), 2, 0);
        picker.Controls.Add(MakeButton("새로고침", (_, _) => ReloadChoices()), 3, 0);
        AddRow(layout, picker);

        pathLabel.Height = Font.Height + 5;
        AddRow(layout, pathLabel);

        var checks = new FlowLayoutPanel { AutoSize = true, Dock = DockStyle.Fill, WrapContents = false };
        obsStatus.Margin = new Padding(3, 4, 16, 7);
        checks.Controls.Add(obsStatus);
        var plugin = new LinkLabel
        {
            Text = "비동기 변환에 필요한 xObsAsyncImageSource",
            AutoSize = true, Margin = new Padding(3, 4, 3, 7)
        };
        plugin.LinkClicked += (_, _) => Run(() =>
            Process.Start(new ProcessStartInfo(PluginPage) { UseShellExecute = true }));
        checks.Controls.Add(plugin);
        AddRow(layout, checks);

        grid.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = "소스 이름", FillWeight = 31 });
        grid.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = "현재 유형", FillWeight = 15 });
        grid.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = "이미지 파일", FillWeight = 54 });
        foreach (DataGridViewColumn column in grid.Columns)
            column.SortMode = DataGridViewColumnSortMode.NotSortable;
        grid.SelectionChanged += (_, _) => UpdateButtons();
        AddRow(layout, grid, fill: true);

        counts.Margin = new Padding(3, 6, 3, 3);
        AddRow(layout, counts);
        selectedAsync = MakeButton("선택 → 비동기", (_, _) => ConvertImages(ImageKind.Async, selectedOnly: true));
        allAsync = MakeButton("전체 → 비동기", (_, _) => ConvertImages(ImageKind.Async, selectedOnly: false));
        selectedStandard = MakeButton("선택 → 일반", (_, _) => ConvertImages(ImageKind.Standard, selectedOnly: true));
        allStandard = MakeButton("전체 → 일반", (_, _) => ConvertImages(ImageKind.Standard, selectedOnly: false));
        restore = MakeButton("백업 복원…", (_, _) => RestoreBackup());
        allAsync.Margin = new Padding(3, 3, 14, 3);
        allStandard.Margin = new Padding(3, 3, 14, 3);
        var actions = new FlowLayoutPanel { AutoSize = true, Dock = DockStyle.Fill, WrapContents = false };
        actions.Controls.AddRange([selectedAsync, allAsync, selectedStandard, allStandard, restore]);
        AddRow(layout, actions);

        Load += (_, _) =>
        {
            CheckObs();
            ReloadChoices(startupPath);
            obsTimer.Start();
        };
        obsTimer.Tick += (_, _) => CheckObs();
        FormClosed += (_, _) => obsTimer.Dispose();
        collections.SelectedIndexChanged += LoadChoice;
    }

    private static void AddRow(TableLayoutPanel layout, Control control, bool fill = false)
    {
        int row = layout.RowCount++;
        layout.RowStyles.Add(fill ? new RowStyle(SizeType.Percent, 100) : new RowStyle(SizeType.AutoSize));
        layout.Controls.Add(control, 0, row);
    }

    private static Button MakeButton(string name, EventHandler click)
    {
        var button = new Button { Text = name, AutoSize = true, Padding = new Padding(4, 0, 4, 0) };
        button.Click += click;
        return button;
    }

    private Choice? CurrentChoice => collections.SelectedItem as Choice;

    private void ReloadChoices(string? preferred = null) => Run(() =>
    {
        string? currentPath = preferred is null ? CurrentChoice?.Path : Path.GetFullPath(preferred);
        var paths = Directory.Exists(DefaultDirectory)
            ? Directory.GetFiles(DefaultDirectory, "*.json").OrderBy(Path.GetFileName).ToList()
            : new List<string>();
        if (currentPath is not null && !paths.Contains(currentPath, StringComparer.OrdinalIgnoreCase))
            paths.Add(currentPath);

        collections.SelectedIndexChanged -= LoadChoice;
        collections.BeginUpdate();
        try
        {
            collections.Items.Clear();
            collections.Items.AddRange(paths.Select(path => new Choice(path)).ToArray());
            int index = paths.FindIndex(path => string.Equals(path, currentPath, StringComparison.OrdinalIgnoreCase));
            collections.SelectedIndex = index >= 0 ? index : paths.Count == 1 ? 0 : -1;
        }
        finally
        {
            collections.EndUpdate();
            collections.SelectedIndexChanged += LoadChoice;
        }
        LoadCollection();
    });

    private void LoadChoice(object? sender, EventArgs args) => LoadCollection();

    private void ChooseCollection()
    {
        using var dialog = new OpenFileDialog
        {
            Title = "OBS 장면 모음 열기", Filter = "OBS 장면 모음 (*.json)|*.json",
            InitialDirectory = CurrentChoice is { } choice ? Path.GetDirectoryName(choice.Path) : DefaultDirectory
        };
        if (dialog.ShowDialog(this) == DialogResult.OK)
            ReloadChoices(dialog.FileName);
    }

    private void LoadCollection()
    {
        collection = null;
        grid.Rows.Clear();
        counts.Text = "";
        pathLabel.Text = CurrentChoice?.Path ?? "";
        activity.Text = "장면 모음을 선택하거나 JSON 파일을 여세요.";
        activity.ToolTipText = "";
        if (CurrentChoice is { } choice)
        {
            Run(() =>
            {
                collection = SceneCollection.Parse(File.ReadAllBytes(choice.Path));
                foreach (ImageSource image in collection.Images)
                {
                    int rowIndex = grid.Rows.Add(image.Name, image.Kind == ImageKind.Async ? "비동기" : "일반", image.File);
                    grid.Rows[rowIndex].Tag = image;
                    grid.Rows[rowIndex].Cells[2].ToolTipText = image.File;
                }
                grid.ClearSelection();
                int standard = collection.Images.Count(image => image.Kind == ImageKind.Standard);
                counts.Text = $"일반 {standard}개 · 비동기 {collection.Images.Count - standard}개";
                activity.Text = collection.Images.Count > 0
                    ? "행을 클릭해 선택합니다. Ctrl 또는 Shift로 여러 행을 선택할 수 있습니다."
                    : "이 장면 모음에 변환할 이미지 소스가 없습니다.";
            });
        }
        UpdateButtons();
    }

    private void CheckObs()
    {
        obsRunning = CollectionFile.IsObsRunning();
        obsStatus.Text = obsRunning ? "OBS 실행 중 · 저장하려면 OBS를 종료하세요" : "OBS 종료됨 · 저장 가능";
        obsStatus.ForeColor = obsRunning ? Color.Firebrick : Color.DarkGreen;
        UpdateButtons();
    }

    private IEnumerable<ImageSource> SelectedImages() =>
        grid.SelectedRows.Cast<DataGridViewRow>().Select(row => row.Tag).OfType<ImageSource>();

    private void UpdateButtons()
    {
        bool canWrite = !obsRunning && collection is not null;
        selectedAsync.Enabled = canWrite && SelectedImages().Any(image => image.Kind == ImageKind.Standard);
        selectedStandard.Enabled = canWrite && SelectedImages().Any(image => image.Kind == ImageKind.Async);
        allAsync.Enabled = canWrite && collection!.Images.Any(image => image.Kind == ImageKind.Standard);
        allStandard.Enabled = canWrite && collection!.Images.Any(image => image.Kind == ImageKind.Async);
        restore.Enabled = !obsRunning && CurrentChoice is { } choice &&
            Directory.Exists(CollectionFile.BackupDirectory(choice.Path));
    }

    private void ConvertImages(ImageKind target, bool selectedOnly) => Run(() =>
    {
        if (CurrentChoice is not { } choice || collection is not { } current)
            return;
        var images = (selectedOnly ? SelectedImages() : current.Images)
            .Where(image => image.Kind != target).ToArray();
        if (images.Length == 0)
            return;

        string? backup = CollectionFile.Replace(choice.Path, current.Original, current.Convert(images, target));
        LoadCollection();
        string kind = target == ImageKind.Async ? "비동기" : "일반";
        activity.Text = $"{images.Length}개를 {kind} 이미지로 변경했습니다. 자동 백업을 저장했습니다.";
        activity.ToolTipText = backup ?? "";
    });

    private void RestoreBackup() => Run(() =>
    {
        if (CurrentChoice is not { } choice)
            return;
        string folder = CollectionFile.BackupDirectory(choice.Path);
        using var dialog = new OpenFileDialog
        {
            Title = "이 장면 모음의 백업 선택", Filter = "변환기 백업 (*.json)|*.json",
            InitialDirectory = folder
        };
        if (dialog.ShowDialog(this) != DialogResult.OK)
            return;
        if (!string.Equals(Path.GetDirectoryName(dialog.FileName), folder, StringComparison.OrdinalIgnoreCase))
            throw new IOException("이 장면 모음의 백업 폴더에 있는 파일을 선택하세요.");

        byte[] backup = File.ReadAllBytes(dialog.FileName);
        SceneCollection.Parse(backup);
        byte[] original = collection?.Original ?? File.ReadAllBytes(choice.Path);
        var answer = MessageBox.Show(this,
            $"선택한 백업으로 '{choice}' 장면 모음 전체를 복원할까요?\n현재 파일도 새로 백업됩니다.",
            Text, MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2);
        if (answer != DialogResult.Yes)
            return;

        string? beforeRestore = CollectionFile.Replace(choice.Path, original, backup);
        LoadCollection();
        activity.Text = beforeRestore is null
            ? "현재 장면 모음과 백업 내용이 같습니다."
            : "백업을 복원했습니다. 복원 직전 파일도 별도로 저장했습니다.";
        activity.ToolTipText = beforeRestore ?? "";
    });

    private void Run(Action operation)
    {
        try
        {
            operation();
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException or
            InvalidDataException or JsonException or ArgumentException or System.ComponentModel.Win32Exception)
        {
            activity.Text = exception is JsonException ? "장면 모음 JSON 형식이 올바르지 않습니다." : exception.Message;
            MessageBox.Show(this, activity.Text, Text, MessageBoxButtons.OK, MessageBoxIcon.Warning);
        }
    }
}
