// SPDX-License-Identifier: GPL-3.0-or-later
//
// DNA Matrix for Windows: a native .scr screen saver.
//
// The rain engine is a port of linux/plasma-wallpaper/.../rain.js, which is
// itself a port of cmatrix.c (old-style scrolling, -b -d 35 -D 3 defaults),
// so names follow it: spaces[], mqId[], mqPos[], MaybeQueueMotif(),
// FillCell(), the run scan that sets hl[], and the callout placement.
//
// Windows calls a screen saver with:
//   /s          run full screen
//   /c[:hwnd]   show the settings dialog
//   /p <hwnd>   draw into the little preview in Screen Saver Settings
// and, for testing only:
//   /w          run in a normal window that does not quit on mouse moves
//   /shot <file.png> [width height frames]   render offscreen to a PNG
//
// Written for the C# 5 compiler that ships with .NET Framework 4 (csc.exe).

using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
using System.Windows.Forms;
using Microsoft.Win32;

namespace Neomycin {

class Motif {
    public readonly string Name, Seq;
    public readonly int Cls;
    public Motif(string name, string seq, int cls) { Name = name; Seq = seq; Cls = cls; }
}

class Theme {
    public readonly string Name, Blurb;
    public readonly Color Bg, Rain, RainAlt, Head;
    public readonly Color[] Accent;
    public readonly char[] Symbols;
    public readonly int SymbolRate, SymbolStrandRate;
    public Theme(string name, string blurb, int bg, int rain, int alt, int head,
                 int[] accents, char[] symbols, int rate, int strandRate) {
        Name = name; Blurb = blurb;
        Bg = Rgb(bg); Rain = Rgb(rain); RainAlt = alt < 0 ? Rain : Rgb(alt); Head = Rgb(head);
        Accent = new Color[accents.Length];
        for (int i = 0; i < accents.Length; i++) Accent[i] = Rgb(accents[i]);
        Symbols = symbols; SymbolRate = rate; SymbolStrandRate = strandRate;
    }
    static Color Rgb(int v) { return Color.FromArgb((v >> 16) & 255, (v >> 8) & 255, v & 255); }
    public static Theme Find(string name) {
        foreach (Theme t in Data.Themes) if (t.Name == name) return t;
        return Data.Themes[0];
    }
}

// ---------------------------------------------------------------- settings

class Settings {
    const string Key = @"Software\Neomycin\DNAMatrix";
    public string Theme = "matrix";
    public int FramesPerSecond = 14;   // 2-30
    public int Rows = 60;              // 16-140
    public int MotifPercent = 35;      // 0-100
    public int MotifMax = 3;           // 0 = no cap
    public bool Labels = true;

    public static Settings Load() {
        Settings s = new Settings();
        using (RegistryKey k = Registry.CurrentUser.OpenSubKey(Key)) {
            if (k == null) return s;
            s.Theme = (string)k.GetValue("theme", s.Theme);
            s.FramesPerSecond = Clamp(k.GetValue("framesPerSecond", s.FramesPerSecond), 2, 30);
            s.Rows = Clamp(k.GetValue("rows", s.Rows), 16, 140);
            s.MotifPercent = Clamp(k.GetValue("motifPercent", s.MotifPercent), 0, 100);
            s.MotifMax = Clamp(k.GetValue("motifMax", s.MotifMax), 0, 20);
            s.Labels = Clamp(k.GetValue("labels", 1), 0, 1) == 1;
        }
        return s;
    }

    public void Save() {
        using (RegistryKey k = Registry.CurrentUser.CreateSubKey(Key)) {
            k.SetValue("theme", Theme);
            k.SetValue("framesPerSecond", FramesPerSecond, RegistryValueKind.DWord);
            k.SetValue("rows", Rows, RegistryValueKind.DWord);
            k.SetValue("motifPercent", MotifPercent, RegistryValueKind.DWord);
            k.SetValue("motifMax", MotifMax, RegistryValueKind.DWord);
            k.SetValue("labels", Labels ? 1 : 0, RegistryValueKind.DWord);
        }
    }

    static int Clamp(object o, int lo, int hi) {
        int v;
        try { v = Convert.ToInt32(o); } catch { return lo; }
        return Math.Max(lo, Math.Min(hi, v));
    }

    public Theme PickTheme(Random rng) {
        if (Theme == "random") return Data.Themes[rng.Next(Data.Themes.Length)];
        return Neomycin.Theme.Find(Theme);
    }
}

// ---------------------------------------------------------------- engine

struct Cell {
    public char V;     // ' ' blank, '&' head, '|' bar, base or symbol
    public int M;      // motif id, -1 = none
    public int P;      // position in the motif
    public bool Sym;   // a theme symbol rather than a base
}

class Callout {
    public int M, SRow, ERow, Col;
    public bool ClipTop, ClipBot;
}

class Placed {
    public Color Color;
    public int BCol, SRow, Mid, TextCol;
    public string Whisker;   // one char per row from SRow
    public string Text;
}

class Engine {
    const char BLANK = ' ', AMP = '&', BAR = '|';
    const int RANDMIN = 33, HIGHNUM = 123, RANDNUM = HIGHNUM - RANDMIN;
    const string BASES = "ACGT";

    public readonly int Cols, Lines;
    public Theme Theme;
    readonly int motifRate, motifMax;
    readonly bool labels;
    readonly Random rng;

    public Cell[][] Grid;      // Grid[j][i], rows 0..Lines (row Lines is off screen)
    public int[][] Hl;         // motif highlighted in a cell, -1 = none
    int[] spaces, mqId, mqPos;
    bool[] symStrand;
    int calloutsPrev;
    List<Callout> callouts = new List<Callout>();
    public List<Placed> PlacedCallouts = new List<Placed>();

    public Engine(int cols, int lines, Settings s, Theme theme, Random rng) {
        Cols = cols; Lines = lines; Theme = theme; this.rng = rng;
        motifRate = s.MotifPercent; motifMax = s.MotifMax; labels = s.Labels;
        Grid = new Cell[cols][];
        Hl = new int[cols][];
        spaces = new int[cols]; mqId = new int[cols]; mqPos = new int[cols];
        symStrand = new bool[cols];
        for (int j = 0; j < cols; j++) mqId[j] = -1;
        for (int j = 0; j < cols; j += 2) {
            Grid[j] = new Cell[lines + 1];
            for (int i = 0; i <= lines; i++) Grid[j][i] = Blank();
            spaces[j] = rng.Next(lines) + 1;
            Hl[j] = new int[lines];
            for (int i = 0; i < lines; i++) Hl[j][i] = -1;
        }
    }

    static Cell Blank() { Cell c; c.V = BLANK; c.M = -1; c.P = 0; c.Sym = false; return c; }
    static Cell Plain(char v) { Cell c = Blank(); c.V = v; return c; }

    int MotifLen(int m) { return Data.Motifs[m].Seq.Length; }

    void MaybeQueueMotif(int j) {
        mqId[j] = -1;
        if (motifRate <= 0) return;
        if (motifMax > 0) {
            int inflight = 0;
            for (int k = 0; k < Cols; k++) if (mqId[k] >= 0) inflight++;
            if (inflight + calloutsPrev >= motifMax) return;
        }
        if (rng.Next(100) >= motifRate) return;
        int maxlen = Lines - 4;
        if (maxlen < 6) return;
        // A class first, then a motif in it, so 46 restriction sites do not
        // drown out the six RBSs. The whole motif has to fit on screen.
        List<int> fits = new List<int>();
        for (int tries = 0; tries < 24; tries++) {
            int c = rng.Next(Data.ClassCount);
            fits.Clear();
            for (int k = 0; k < Data.Motifs.Length; k++)
                if (Data.Motifs[k].Cls == c && MotifLen(k) <= maxlen) fits.Add(k);
            if (fits.Count == 0) continue;
            mqId[j] = fits[rng.Next(fits.Count)];
            mqPos[j] = 0;
            return;
        }
    }

    // A motif is emitted back to front so it still reads 5' -> 3' down the screen.
    Cell FillCell(int j) {
        int m = mqId[j];
        Cell c = Blank();
        if (m >= 0) {
            string seq = Data.Motifs[m].Seq;
            int p = seq.Length - 1 - mqPos[j];
            if (++mqPos[j] >= seq.Length) mqId[j] = -1;
            c.V = seq[p]; c.M = m; c.P = p;
            return c;
        }
        Theme t = Theme;
        if (t.Symbols.Length > 0 &&
            (symStrand[j] || rng.Next(1000) < t.SymbolRate)) {
            c.V = t.Symbols[rng.Next(t.Symbols.Length)];
            c.Sym = true;
            return c;
        }
        c.V = BASES[rng.Next(4)];
        return c;
    }

    void StepColumn(int j) {
        Cell[] col = Grid[j];
        Cell above = col[0];
        int random = rng.Next(RANDNUM + 8) + RANDMIN;
        Cell top;
        if (above.V == AMP && !above.Sym) {
            top = Plain(BAR);
        } else if (above.V == BLANK) {
            if (spaces[j] > 0) {
                top = Blank();
                spaces[j]--;
            } else {
                if (rng.Next(3) == 1) {
                    top = Plain(AMP);
                    symStrand[j] = false;
                } else {
                    MaybeQueueMotif(j);
                    symStrand[j] = mqId[j] < 0 && Theme.Symbols.Length > 0
                                   && rng.Next(100) < Theme.SymbolStrandRate;
                    top = FillCell(j);
                }
                spaces[j] = rng.Next(Lines) + 1;
            }
        } else if (random > HIGHNUM && above.V != BAR && mqId[j] < 0) {
            top = Blank();
            mqId[j] = -1;
            symStrand[j] = false;
        } else {
            top = FillCell(j);
        }
        Array.Copy(col, 0, col, 1, Lines);
        col[0] = top;
    }

    // Highlight a motif once three bases of it are on screen, and offer a
    // label once enough of it is visible.
    void ScanColumn(int j) {
        Cell[] col = Grid[j];
        int[] hl = Hl[j];
        int z = Lines - 1;
        for (int k = 0; k < Lines; k++) hl[k] = -1;
        int i = 0;
        while (i <= z) {
            int m = col[i].M;
            if (m >= 0) {
                int st = i, first = col[i].P;
                while (i + 1 <= z && col[i + 1].M == m && col[i + 1].P == col[i].P + 1) i++;
                int last = col[i].P;
                int vis = last - first + 1;
                int len = MotifLen(m);
                int need = len < 3 ? len : 3;
                int labelNeed = len <= 8 ? len : 6;
                if (labelNeed < need) labelNeed = need;
                if (vis >= need) {
                    for (int k = st; k <= i; k++) hl[k] = m;
                    if (vis >= labelNeed && callouts.Count < Cols) {
                        Callout co = new Callout();
                        co.M = m; co.SRow = st; co.ERow = i; co.Col = j;
                        co.ClipTop = first > 0; co.ClipBot = last < len - 1;
                        callouts.Add(co);
                    }
                }
            }
            i++;
        }
    }

    bool[] busy;

    bool CellsBusy(int r1, int r2, int c1, int c2) {
        if (r1 < 0 || c1 < 0 || r2 > Lines - 1 || c2 > Cols - 2) return true;
        for (int r = r1; r <= r2; r++)
            for (int c = c1; c <= c2; c++)
                if (busy[r * Cols + c]) return true;
        return false;
    }

    void Claim(int r1, int r2, int c1, int c2) {
        for (int r = Math.Max(r1, 0); r <= r2 && r < Lines; r++)
            for (int c = Math.Max(c1, 0); c <= c2 && c < Cols; c++)
                busy[r * Cols + c] = true;
    }

    // A bracket on the right of the strand, else on the left, only where
    // every cell is still free.
    void PlaceCallouts() {
        PlacedCallouts = new List<Placed>();
        if (busy == null) busy = new bool[Lines * Cols];
        else Array.Clear(busy, 0, busy.Length);
        foreach (Callout co in callouts) {
            string name = Data.Motifs[co.M].Name;
            int nlen = name.Length + (co.ClipTop ? 1 : 0) + (co.ClipBot ? 1 : 0);
            int mid = (co.SRow + co.ERow) / 2;
            bool right = true, placed = false;
            int bcol = 0, tcol = 0, lo = 0, hi = 0;
            if (nlen > 64 - 12) continue;
            for (int r = 0; r < 2 && !placed; r++) {
                right = r == 0;
                if (right) { bcol = co.Col + 1; tcol = bcol + 3; lo = bcol; hi = tcol + nlen; }
                else { bcol = co.Col - 1; tcol = bcol - 2 - nlen; lo = tcol - 1; hi = bcol; }
                if (!CellsBusy(co.SRow, co.ERow, bcol - 1, bcol + 1) && !CellsBusy(mid, mid, lo, hi))
                    placed = true;
            }
            if (!placed) continue;
            Claim(co.SRow, co.ERow, bcol - 1, bcol + 1);
            Claim(mid, mid, lo, hi);

            System.Text.StringBuilder w = new System.Text.StringBuilder();
            for (int row = co.SRow; row <= co.ERow && co.ERow != co.SRow; row++) {
                if (row == co.SRow) w.Append(co.ClipTop ? '│' : (right ? '╮' : '╭'));
                else if (row == co.ERow) w.Append(co.ClipBot ? '│' : (right ? '╯' : '╰'));
                else w.Append('│');
            }
            string lbl = " " + (co.ClipTop ? "…" : "") + name + (co.ClipBot ? "…" : "") + " ";
            Placed p = new Placed();
            p.Color = Theme.Accent[Data.Motifs[co.M].Cls];
            p.BCol = bcol; p.SRow = co.SRow; p.Mid = mid;
            p.Whisker = w.ToString();
            p.TextCol = right ? bcol : tcol - 1;
            p.Text = right ? "├─" + lbl : lbl + "─┤";
            PlacedCallouts.Add(p);
        }
    }

    public void Tick() {
        callouts.Clear();
        for (int j = 0; j < Cols; j += 2) {
            StepColumn(j);
            ScanColumn(j);
        }
        if (labels) PlaceCallouts(); else PlacedCallouts = new List<Placed>();
        calloutsPrev = callouts.Count;
    }

    // Style of one cell, as cmatrix draws it with -b: motif bases in their
    // class colour and bold, the '&' head bold, '|' bold, T bold.
    public bool CellStyle(int i, int j, out char ch, out Color color, out bool bold) {
        Cell c = Grid[j][i];
        int m = Hl[j][i];
        ch = c.V; color = Theme.Rain; bold = false;
        if (m >= 0) { color = Theme.Accent[Data.Motifs[m].Cls]; bold = true; return true; }
        if (c.V == BLANK) return false;
        Color rain = (j / 2) % 2 == 1 ? Theme.RainAlt : Theme.Rain;
        if (c.Sym) { color = rain; return true; }
        if (c.V == AMP) { color = Theme.Head; bold = true; return true; }
        if (c.V == BAR) { color = rain; bold = true; return true; }
        color = rain; bold = c.V % 2 == 0;
        return true;
    }
}

// ---------------------------------------------------------------- renderer

class Renderer : IDisposable {
    public readonly int CellW, CellH, Cols, Lines;
    readonly Font regular, boldFont;
    readonly Dictionary<long, Bitmap> cache = new Dictionary<long, Bitmap>();
    Color bg;

    public Renderer(int width, int height, int rows) {
        Lines = Math.Max(8, rows);
        CellH = Math.Max(4, height / Lines);
        float px = CellH * 0.82f;
        regular = new Font("Consolas", px, FontStyle.Regular, GraphicsUnit.Pixel);
        boldFont = new Font("Consolas", px, FontStyle.Bold, GraphicsUnit.Pixel);
        Size sz = TextRenderer.MeasureText("M", regular, new Size(1000, 1000),
                                           TextFormatFlags.NoPadding);
        CellW = Math.Max(3, sz.Width);
        Cols = Math.Max(4, width / CellW);
        Lines = Math.Max(8, height / CellH);
    }

    Bitmap Glyph(char ch, Color color, bool bold) {
        long key = ((long)ch << 32) | ((long)(color.ToArgb() & 0xffffff) << 1) | (bold ? 1L : 0L);
        Bitmap b;
        if (cache.TryGetValue(key, out b)) return b;
        b = new Bitmap(CellW, CellH, PixelFormat.Format32bppPArgb);
        using (Graphics g = Graphics.FromImage(b)) {
            g.Clear(bg);
            TextRenderer.DrawText(g, ch.ToString(), bold ? boldFont : regular,
                new Rectangle(0, 0, CellW, CellH), color, bg,
                TextFormatFlags.NoPadding | TextFormatFlags.HorizontalCenter |
                TextFormatFlags.VerticalCenter | TextFormatFlags.NoPrefix);
        }
        cache[key] = b;
        return b;
    }

    public void Draw(Graphics g, Engine e) {
        if (bg != e.Theme.Bg) {
            foreach (Bitmap b in cache.Values) b.Dispose();
            cache.Clear();
            bg = e.Theme.Bg;
        }
        g.Clear(bg);
        char ch; Color color; bool bold;
        for (int j = 0; j < e.Cols; j += 2)
            for (int i = 0; i < e.Lines; i++)
                if (e.CellStyle(i, j, out ch, out color, out bold))
                    g.DrawImageUnscaled(Glyph(ch, color, bold), j * CellW, i * CellH);
        foreach (Placed p in e.PlacedCallouts) {
            for (int k = 0; k < p.Whisker.Length; k++)
                g.DrawImageUnscaled(Glyph(p.Whisker[k], p.Color, false), p.BCol * CellW, (p.SRow + k) * CellH);
            for (int k = 0; k < p.Text.Length; k++) {
                int c = p.TextCol + k;
                if (c >= 0 && c < e.Cols)
                    g.DrawImageUnscaled(Glyph(p.Text[k], p.Color, true), c * CellW, p.Mid * CellH);
            }
        }
    }

    public void Dispose() {
        foreach (Bitmap b in cache.Values) b.Dispose();
        cache.Clear();
        regular.Dispose(); boldFont.Dispose();
    }
}

// ---------------------------------------------------------------- window

class SaverForm : Form {
    readonly Settings settings;
    readonly bool quitOnInput;
    readonly Random rng;
    Renderer renderer;
    Engine engine;
    Point? mouseStart;

    public SaverForm(Settings s, Random rng, bool quitOnInput) {
        settings = s; this.rng = rng; this.quitOnInput = quitOnInput;
        SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint |
                 ControlStyles.OptimizedDoubleBuffer | ControlStyles.Opaque, true);
        BackColor = Color.Black;
        Text = "DNA Matrix";
    }

    protected override void OnResize(EventArgs e) {
        base.OnResize(e);
        Rebuild();
    }

    void Rebuild() {
        if (ClientSize.Width < 8 || ClientSize.Height < 8) return;
        // The preview is tiny: scale the row count down so letters stay legible.
        int rows = ClientSize.Height < 300 ? Math.Max(16, ClientSize.Height / 6) : settings.Rows;
        if (renderer != null) renderer.Dispose();
        renderer = new Renderer(ClientSize.Width, ClientSize.Height, rows);
        Theme theme = engine != null ? engine.Theme : settings.PickTheme(rng);
        engine = new Engine(renderer.Cols, renderer.Lines, settings, theme, rng);
        Invalidate();
    }

    public void Step() {
        if (engine == null) return;
        engine.Tick();
        Invalidate();
    }

    protected override void OnPaint(PaintEventArgs e) {
        if (engine == null || renderer == null) { e.Graphics.Clear(Color.Black); return; }
        renderer.Draw(e.Graphics, engine);
    }

    protected override void OnMouseMove(MouseEventArgs e) {
        base.OnMouseMove(e);
        if (!quitOnInput) return;
        if (mouseStart == null) { mouseStart = e.Location; return; }
        if (Math.Abs(e.X - mouseStart.Value.X) > 8 || Math.Abs(e.Y - mouseStart.Value.Y) > 8)
            Application.Exit();
    }

    protected override void OnMouseDown(MouseEventArgs e) {
        base.OnMouseDown(e);
        if (quitOnInput) Application.Exit();
    }

    protected override void OnKeyDown(KeyEventArgs e) {
        base.OnKeyDown(e);
        if (quitOnInput) { Application.Exit(); return; }
        if (e.KeyCode == Keys.T && engine != null) {   // test window: cycle themes like the terminal 't'
            int n = Array.IndexOf(Data.Themes, engine.Theme);
            engine.Theme = Data.Themes[(n + 1) % Data.Themes.Length];
            Text = "DNA Matrix - " + engine.Theme.Name;
        }
        if (e.KeyCode == Keys.Escape || e.KeyCode == Keys.Q) Close();
    }
}

// ---------------------------------------------------------------- settings dialog

class ConfigForm : Form {
    readonly Settings s;
    ComboBox theme;
    NumericUpDown fps, rows, pct, max;
    CheckBox labels;

    public ConfigForm(Settings s) {
        this.s = s;
        Text = "DNA Matrix Settings";
        FormBorderStyle = FormBorderStyle.FixedDialog;
        MaximizeBox = false; MinimizeBox = false;
        StartPosition = FormStartPosition.CenterScreen;
        AutoScaleMode = AutoScaleMode.Font;
        Font = SystemFonts.MessageBoxFont;

        TableLayoutPanel t = new TableLayoutPanel();
        t.ColumnCount = 2; t.Dock = DockStyle.Fill; t.Padding = new Padding(12);
        t.AutoSize = true;
        t.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        t.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));

        theme = new ComboBox();
        theme.DropDownStyle = ComboBoxStyle.DropDownList;
        theme.Width = 320;
        foreach (Theme th in Data.Themes) theme.Items.Add(th.Name + " - " + th.Blurb);
        theme.Items.Add("random - a different one every time");
        int idx = s.Theme == "random" ? Data.Themes.Length : Array.IndexOf(Data.Themes, Theme.Find(s.Theme));
        theme.SelectedIndex = idx;
        Row(t, "Theme", theme);
        fps = Num(s.FramesPerSecond, 2, 30); Row(t, "Speed (frames per second)", fps);
        rows = Num(s.Rows, 16, 140); Row(t, "Rows on screen (fewer = bigger text)", rows);
        pct = Num(s.MotifPercent, 0, 100); Row(t, "Chance a strand carries a motif (%)", pct);
        max = Num(s.MotifMax, 0, 20); Row(t, "Most motifs on screen (0 = no cap)", max);
        labels = new CheckBox(); labels.Text = "Name the motifs with callouts"; labels.Checked = s.Labels;
        labels.AutoSize = true;
        t.Controls.Add(new Label()); t.Controls.Add(labels);

        FlowLayoutPanel buttons = new FlowLayoutPanel();
        buttons.FlowDirection = FlowDirection.RightToLeft; buttons.AutoSize = true; buttons.Dock = DockStyle.Fill;
        Button cancel = new Button(); cancel.Text = "Cancel"; cancel.DialogResult = DialogResult.Cancel;
        Button ok = new Button(); ok.Text = "OK"; ok.DialogResult = DialogResult.OK;
        ok.Click += delegate { Commit(); };
        buttons.Controls.Add(cancel); buttons.Controls.Add(ok);
        t.Controls.Add(new Label()); t.Controls.Add(buttons);
        AcceptButton = ok; CancelButton = cancel;

        Controls.Add(t);
        AutoSize = true; AutoSizeMode = AutoSizeMode.GrowAndShrink;
    }

    static NumericUpDown Num(int v, int lo, int hi) {
        NumericUpDown n = new NumericUpDown();
        n.Minimum = lo; n.Maximum = hi; n.Value = Math.Max(lo, Math.Min(hi, v)); n.Width = 70;
        return n;
    }

    static void Row(TableLayoutPanel t, string label, Control c) {
        Label l = new Label(); l.Text = label; l.AutoSize = true; l.Anchor = AnchorStyles.Left;
        l.Margin = new Padding(3, 6, 12, 3);
        t.Controls.Add(l); t.Controls.Add(c);
    }

    void Commit() {
        s.Theme = theme.SelectedIndex >= Data.Themes.Length ? "random" : Data.Themes[theme.SelectedIndex].Name;
        s.FramesPerSecond = (int)fps.Value; s.Rows = (int)rows.Value;
        s.MotifPercent = (int)pct.Value; s.MotifMax = (int)max.Value;
        s.Labels = labels.Checked;
        s.Save();
    }
}

// ---------------------------------------------------------------- entry point

static class Program {
    [DllImport("user32.dll")] static extern IntPtr SetParent(IntPtr child, IntPtr parent);
    [DllImport("user32.dll")] static extern int SetWindowLong(IntPtr hWnd, int index, int value);
    [DllImport("user32.dll")] static extern int GetWindowLong(IntPtr hWnd, int index);
    [DllImport("user32.dll")] static extern bool GetClientRect(IntPtr hWnd, out RECT rect);
    [DllImport("user32.dll")] static extern bool IsWindow(IntPtr hWnd);
    [DllImport("user32.dll")] static extern bool SetProcessDPIAware();
    [StructLayout(LayoutKind.Sequential)] struct RECT { public int Left, Top, Right, Bottom; }
    const int GWL_STYLE = -16, WS_CHILD = 0x40000000, WS_POPUP = unchecked((int)0x80000000);

    [STAThread]
    static int Main(string[] args) {
        try { SetProcessDPIAware(); } catch { }
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);

        // Accepts /s, -s, s, /c:1234 and "/p 1234". Git Bash rewrites a bare
        // "/s" into the drive path "S:/", which this reads as "s" too.
        string mode = "c", arg = null;
        List<string> rest = new List<string>();
        if (args.Length > 0) {
            string a = args[0].Trim().TrimStart('/', '-');
            int colon = a.IndexOf(':');
            if (colon > 0) {
                arg = a.Substring(colon + 1).Trim('/', '\\');
                if (arg.Length == 0) arg = null;
                a = a.Substring(0, colon);
            }
            mode = a.ToLowerInvariant();
            for (int i = 1; i < args.Length; i++) rest.Add(args[i]);
            if (arg == null && rest.Count > 0) arg = rest[0];
        }

        Settings s = Settings.Load();
        Random rng = new Random();

        switch (mode) {
        case "s": return RunFullScreen(s, rng);
        case "p": return RunPreview(s, rng, arg);
        case "w": return RunWindow(s, rng);
        case "shot": return Shot(s, rng, rest);
        default:
            using (ConfigForm f = new ConfigForm(s)) f.ShowDialog();
            return 0;
        }
    }

    static Timer StartTimer(Settings s, List<SaverForm> forms) {
        Timer t = new Timer();
        t.Interval = Math.Max(15, 1000 / s.FramesPerSecond);
        t.Tick += delegate { foreach (SaverForm f in forms) f.Step(); };
        t.Start();
        return t;
    }

    static int RunFullScreen(Settings s, Random rng) {
        List<SaverForm> forms = new List<SaverForm>();
        foreach (Screen sc in Screen.AllScreens) {
            SaverForm f = new SaverForm(s, rng, true);
            f.FormBorderStyle = FormBorderStyle.None;
            f.StartPosition = FormStartPosition.Manual;
            f.Bounds = sc.Bounds;
            f.TopMost = true;
            f.ShowInTaskbar = false;
            forms.Add(f);
        }
        Cursor.Hide();
        foreach (SaverForm f in forms) f.Show();
        forms[0].Activate();
        StartTimer(s, forms);
        Application.Run();
        return 0;
    }

    static int RunPreview(Settings s, Random rng, string hwndText) {
        long h;
        if (hwndText == null || !long.TryParse(hwndText, out h)) return 1;
        IntPtr parent = new IntPtr(h);
        RECT r;
        GetClientRect(parent, out r);
        SaverForm f = new SaverForm(s, rng, false);
        f.FormBorderStyle = FormBorderStyle.None;
        f.ShowInTaskbar = false;
        f.StartPosition = FormStartPosition.Manual;
        f.CreateControl();
        IntPtr me = f.Handle;
        SetWindowLong(me, GWL_STYLE, (GetWindowLong(me, GWL_STYLE) | WS_CHILD) & ~WS_POPUP);
        SetParent(me, parent);
        f.Location = Point.Empty;
        f.Size = new Size(r.Right - r.Left, r.Bottom - r.Top);
        f.Show();
        List<SaverForm> forms = new List<SaverForm>(); forms.Add(f);
        Timer t = StartTimer(s, forms);
        t.Tick += delegate { if (!IsWindow(parent)) Application.Exit(); };
        Application.Run();
        return 0;
    }

    static int RunWindow(Settings s, Random rng) {
        SaverForm f = new SaverForm(s, rng, false);
        f.ClientSize = new Size(1280, 720);
        f.StartPosition = FormStartPosition.CenterScreen;
        List<SaverForm> forms = new List<SaverForm>(); forms.Add(f);
        StartTimer(s, forms);
        Application.Run(f);
        return 0;
    }

    // /shot out.png [width height frames] - offscreen render, for checking a build.
    static int Shot(Settings s, Random rng, List<string> a) {
        if (a.Count < 1) return 1;
        int w = a.Count > 1 ? int.Parse(a[1]) : 1600;
        int h = a.Count > 2 ? int.Parse(a[2]) : 900;
        int frames = a.Count > 3 ? int.Parse(a[3]) : 200;
        using (Renderer r = new Renderer(w, h, s.Rows))
        using (Bitmap bmp = new Bitmap(w, h, PixelFormat.Format32bppPArgb))
        using (Graphics g = Graphics.FromImage(bmp)) {
            Engine e = new Engine(r.Cols, r.Lines, s, s.PickTheme(rng), rng);
            for (int i = 0; i < frames; i++) e.Tick();
            r.Draw(g, e);
            bmp.Save(a[0], ImageFormat.Png);
        }
        return 0;
    }
}

}
