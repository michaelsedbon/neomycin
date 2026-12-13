# Running dnamatrix as a screensaver

Different things, because the platforms work differently:

| | macOS | Linux | Windows |
|---|---|---|---|
| What runs | `DNA Matrix.saver` — a native screensaver with its own renderer | the `dnamatrix` terminal program inside a terminal | `DNA Matrix.scr` — a native screensaver with its own renderer |
| All displays | yes, macOS creates one instance per screen | yes, xscreensaver does it | yes, one window per screen |
| Starts on idle | yes, System Settings sets the delay | yes | yes, Screen Saver Settings sets the delay |
| Over the lock screen | yes | yes with xscreensaver; on KDE Plasma as the lock-screen wallpaper | no — Windows shows the logon screen on resume |
| Quits on input | yes, any key or mouse movement | yes | yes, any key, click or mouse movement |

The sequences are the same on both: `saver/Sources/Motifs.swift` is **generated** from
`dna_motifs.h` by `saver/tools/gen_motifs.py`, which `build.sh` runs every time. Edit the
header, rebuild, and both the terminal program and the screensaver change together.

## macOS

```bash
cd saver
./build.sh install
```

Then open **System Settings → Screen Saver**, pick **DNA Matrix**, and set the idle
delay under **Lock Screen**. It appears on every connected display automatically.

The saver is ad-hoc signed by `build.sh`. If macOS refuses to load it, check
**System Settings → Privacy & Security** for a prompt to allow it, and make sure the
bundle is at `~/Library/Screen Savers/DNA Matrix.saver`.

Settings live in a defaults domain, so you can change them without rebuilding
(log out and back in, or reselect the saver, for them to take effect):

| Key | Default | What it does |
|---|---|---|
| `theme` | `matrix` | Colour theme, or `random`. Same names as the program's `-T` |
| `framesPerSecond` | 14 | Scroll speed. Lower is slower and easier to read (2–30) |
| `rows` | 60 | Rows of text to fit on screen — fewer rows means bigger characters (16–140) |
| `motifPercent` | 35 | Percent chance a strand carries a motif (0–100) |
| `motifMax` | 3 | Most motifs on screen at once; 0 removes the cap |
| `labels` | true | `false` highlights motifs but draws no callouts |
| `variableColumnSpeed` | true | `false` makes every column fall at the same rate |

```bash
saver/dnamatrix-config theme cyberpunk      # colours
saver/dnamatrix-config framesPerSecond 8    # slower
defaults write com.sedbon.dnamatrix.saver rows            -int 40   # bigger text
defaults write com.sedbon.dnamatrix.saver motifPercent    -int 60
defaults write com.sedbon.dnamatrix.saver motifMax        -int 5
defaults write com.sedbon.dnamatrix.saver labels          -bool NO
```

Read them back with `defaults read com.sedbon.dnamatrix.saver`, and undo one with
`defaults delete com.sedbon.dnamatrix.saver framesPerSecond`.

`saver/tools/main.swift` is an offscreen harness (`render_frames`) that renders the saver
to PNG frames without turning it on. Nothing builds it yet: neither `build.sh` nor CMake
has a rule for it.

## Linux — X11 with xscreensaver

```bash
sudo cp linux/dnamatrix-xscreensaver /usr/local/bin/
sudo cp build/dnamatrix /usr/local/bin/
```

Add it to the `programs:` list in `~/.xscreensaver`:

```
	"DNA Matrix"  dnamatrix-xscreensaver			\n\
```

Then `xscreensaver-settings` → pick it from the list. xscreensaver draws it on every
screen, starts it on idle and kills it on input, so there is nothing else to configure.
It works by drawing a terminal into the window xscreensaver provides
(`$XSCREENSAVER_WINDOW`) and running dnamatrix inside it — the look is the terminal's, so
set your preferred font size with `DNAMATRIX_FONT_SIZE` and options with `DNAMATRIX_ARGS`.

## Linux — Wayland

Wayland has no screensaver protocol, so this is honestly just "fullscreen terminals on a
timer", with no lock-screen integration:

```bash
sudo cp linux/dnamatrix-wayland /usr/local/bin/
swayidle \
    timeout 300 'dnamatrix-wayland' \
    resume      'pkill -f "dnamatrix-wayland-instanc[e]"'
```

Keep the `[e]`: it stops the pattern from matching swayidle's own command line, which
holds this resume string, so `pkill` closes the terminals and leaves swayidle running.
Leave out `-w`: it makes swayidle wait for the wrapper, which runs until its windows
close, so the resume command never runs.

Works on sway, Hyprland and KDE Plasma (one window per screen; on Plasma a KWin script
places them). `DNAMATRIX_FONT_SIZE` sets the letter size, and `DNAMATRIX_ARGS_0`,
`DNAMATRIX_ARGS_1`, ... give each screen its own flags, e.g. `DNAMATRIX_ARGS_1="-T ice"`.

Pair it with `swaylock` or `hyprlock` if you want the screen actually locked.

## Linux on KDE Plasma: the lock screen

On Wayland nothing can draw over the lock screen, so once the screen is locked the
terminals above run behind it, unseen. Plasma's lock screen does draw a wallpaper,
though, and wallpapers are plugins. `linux/plasma-wallpaper/neomycin.dnamatrix` is one:
the dnamatrix rain ported to QML (`contents/ui/rain.js` follows `cmatrix.c` name for
name), with the program's defaults: old-style scrolling, the built-in motif table, the
`matrix` colours and the callout labels. Each screen gets its own rain.

```bash
kpackagetool6 --type Plasma/Wallpaper --install linux/plasma-wallpaper/neomycin.dnamatrix
kwriteconfig6 --file kscreenlockerrc --group Greeter --key WallpaperPlugin neomycin.dnamatrix
```

Back to Plasma's slideshow: the same `kwriteconfig6` line with `org.kde.slideshow`.

Its settings match `dnamatrix-wayland`'s defaults and can be changed in **System
Settings → Screen Locking → Appearance**, or directly:

| Key | Default | What it does |
|---|---|---|
| `FontSize` | 19 | Letter size in points |
| `MotifChance` | 35 | Percent chance a strand carries a motif (`-d`) |
| `MaxMotifs` | 3 | Most motifs on screen at once, 0 = no cap (`-D`) |
| `Labels` | true | `false` highlights motifs but draws no callouts (`-X`) |
| `Delay` | 7 | One frame every `Delay` × 10 ms (`-u`) |
| `BackgroundColor` | `#000000` | foot's own background is `#242424` |

```bash
kwriteconfig6 --file kscreenlockerrc --group Greeter --group Wallpaper \
    --group neomycin.dnamatrix --group General --key FontSize 16
```

Like the macOS saver's `Motifs.swift`, `contents/ui/motifs.js` is **generated** from
`dna_motifs.h` and `dna_themes.h`, by `linux/plasma-wallpaper/gen_motifs.py`. Run it
after editing the header (`--check` only reports whether the file is stale). Three checks
need no running Plasma (`/usr/lib64/qt6/bin/qml` is Fedora's path; elsewhere try `qml6` or
`/usr/lib/qt6/bin/qml`):

```bash
# the engine: motifs intact, labels never overlap, rows redrawn when needed (prints PASS)
QT_QPA_PLATFORM=offscreen /usr/lib64/qt6/bin/qml linux/plasma-wallpaper/test/engine_test.qml
# the settings page loads the way System Settings loads it (prints PASS; needs Kirigami)
QT_QPA_PLATFORM=offscreen /usr/lib64/qt6/bin/qml linux/plasma-wallpaper/test/config_test.qml
# the rain in a plain window (add -- --grab out.png to save a frame instead)
/usr/lib64/qt6/bin/qml linux/plasma-wallpaper/test/preview.qml
```

A step-by-step version of all of this, with troubleshooting: [INSTALL.md](INSTALL.md).

## Windows

```powershell
.\windows\build.ps1 install
```

`build.ps1` regenerates `windows/Motifs.cs` from `dna_motifs.h` and `dna_themes.h` with
`windows/gen_motifs.py` (if Python is on the PATH; otherwise it uses the checked-in copy),
compiles `windows/DNA Matrix.scr` with the `csc.exe` that ships with .NET Framework 4, and
with `install` makes it the current screen saver and opens **Screen Saver Settings**. Set
the wait time there; **Settings…** opens its options and **Preview** runs it. Plain
`.\windows\build.ps1` only builds.

The renderer is a C# port of the Plasma wallpaper's `rain.js`, so it is the same
cmatrix-style rain with the same motif scan and callout placement, plus every theme from
`dna_themes.h`, including the symbol rain of `barbie`, `christmas`, `hanukkah` and `ice`.

Settings live in the registry under `HKCU\Software\Neomycin\DNAMatrix`:

| Value | Default | What it does |
|---|---|---|
| `theme` | `matrix` | Colour theme, or `random` |
| `framesPerSecond` | 14 | Scroll speed (2–30) |
| `rows` | 60 | Rows of text on screen — fewer means bigger characters (16–140) |
| `motifPercent` | 35 | Percent chance a strand carries a motif (0–100) |
| `motifMax` | 3 | Most motifs on screen at once; 0 removes the cap |
| `labels` | 1 | 0 highlights motifs but draws no callouts |

The `.scr` takes the switches Windows passes a screen saver — `/s` full screen, `/c` the
settings dialog, `/p <hwnd>` the preview — and two for testing: `/w` runs it in a normal
window (`t` cycles the themes, `q` quits), and `/shot out.png [width height frames]`
renders a frame to a PNG without opening a window.

Windows starts a `.scr` with `/s` whatever follows it when it is double-clicked or run
from PowerShell as `& "...\DNA Matrix.scr" /c`. To pass a switch, start it directly:

```powershell
Start-Process -NoNewWindow ".\windows\DNA Matrix.scr" -ArgumentList '/c'
```

Some antivirus products flag a freshly compiled, unsigned `.scr` on heuristics alone. If
the file vanishes right after building, add an exception for the `windows` folder.
